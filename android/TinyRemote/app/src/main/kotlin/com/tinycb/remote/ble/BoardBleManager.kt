package com.tinycb.remote.ble

import android.annotation.SuppressLint
import android.bluetooth.BluetoothDevice
import android.content.Context
import android.os.Handler
import android.os.Looper
import android.util.Log
import com.tinycb.remote.model.BoardStatus
import com.tinycb.remote.model.LibraryEntry
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow
import java.util.UUID

/**
 * Manages TinyControlBoard BLE orchestration, protocol parsing, and published
 * state while [BleGattClient] owns Android scan and GATT operations.
 *
 * All GATT callbacks arrive on a Binder thread; StateFlow updates are
 * thread-safe by design.
 */
@SuppressLint("MissingPermission")
class BoardBleManager(context: Context) {

    private val appContext = context.applicationContext
    // ── Public state ────────────────────────────────────────────────────────
    private val _connectionState = MutableStateFlow<ConnectionState>(ConnectionState.Idle)
    val connectionState: StateFlow<ConnectionState> = _connectionState

    private val _status = MutableStateFlow<BoardStatus?>(null)
    val status: StateFlow<BoardStatus?> = _status

    private val _selectedViewId = MutableStateFlow<Int?>(null)
    val selectedViewId: StateFlow<Int?> = _selectedViewId

    private val _libraryListing = MutableStateFlow<List<LibraryEntry>>(emptyList())
    val libraryListing: StateFlow<List<LibraryEntry>> = _libraryListing

    private val _playlistNameEntries = MutableStateFlow<List<LibraryEntry>?>(null)
    val playlistNameEntries: StateFlow<List<LibraryEntry>?> = _playlistNameEntries

    private val _playlistOpResult = MutableStateFlow<BleProtocol.PlaylistOpResult?>(null)
    val playlistOpResult: StateFlow<BleProtocol.PlaylistOpResult?> = _playlistOpResult

    private val _searchResults = MutableStateFlow<List<LibraryEntry>?>(null)
    val searchResults: StateFlow<List<LibraryEntry>?> = _searchResults

    // When true, incoming MSG_LIBRARY_ENTRY notifications populate playlistNameEntries
    // instead of libraryListing (see requestPlaylistNames()).
    @Volatile private var playlistNameMode = false

    // When true, incoming MSG_LIBRARY_ENTRY notifications populate searchResults
    // instead of libraryListing (see searchArtist()/searchAlbum()/searchAny()).
    @Volatile private var searchMode = false

    @Volatile private var lastDevice: BluetoothDevice? = null
    @Volatile private var isManualDisconnect = false

    // ── Internal state ──────────────────────────────────────────────────────
    private val discoveredDevices = mutableListOf<BluetoothDevice>()
    @Volatile private var libraryNotificationsReady = false
    @Volatile private var pendingLibraryCommand: ByteArray? = null
    private val mainHandler = Handler(Looper.getMainLooper())
    private val connectTimeoutMs = 15_000L
    private val connectTimeoutRunnable = Runnable {
        if (_connectionState.value is ConnectionState.Connecting) {
            Log.w(TAG, "Connection timed out after ${connectTimeoutMs}ms")
            bleClient.close()
            _connectionState.value = ConnectionState.Error(
                "Connection timed out.\nMake sure the board is powered on and BLE firmware is running."
            )
        }
    }

    private lateinit var bleClient: BleGattClient

    private val bleClientListener: BleGattClient.Listener = object : BleGattClient.Listener {
        override fun onDeviceFound(device: BluetoothDevice) {
            if (discoveredDevices.none { it.address == device.address }) {
                discoveredDevices.add(device)
                _connectionState.value = ConnectionState.DevicesFound(discoveredDevices.toList())
                Log.d(TAG, "Found device: ${device.address}")
            }
        }

        override fun onScanFailed(errorCode: Int) {
            Log.e(TAG, "Scan failed: $errorCode")
            _connectionState.value = ConnectionState.Error("BLE scan failed (code $errorCode)")
        }

        override fun onConnected() {
            mainHandler.removeCallbacks(connectTimeoutRunnable)
        }

        override fun onDisconnected(status: Int, wasSuccessful: Boolean) {
            mainHandler.removeCallbacks(connectTimeoutRunnable)
            libraryNotificationsReady = false
            pendingLibraryCommand = null

            if (!isManualDisconnect && lastDevice != null) {
                Log.i(TAG, "Unexpected disconnection; attempting auto-reconnect...")
                mainHandler.postDelayed({
                    lastDevice?.let { connect(it) }
                }, 2000L)
            }

            if (!wasSuccessful && !isManualDisconnect) {
                _connectionState.value = ConnectionState.Error("Connection lost (GATT status $status). Reconnecting…")
            } else {
                _connectionState.value = ConnectionState.Disconnected
            }
            _status.value = null
            _libraryListing.value = emptyList()
            _playlistNameEntries.value = null
            _playlistOpResult.value = null
            _searchResults.value = null
            playlistNameMode = false
            searchMode = false
        }

        override fun onServicesReady(device: BluetoothDevice) {
            Log.i(TAG, "All characteristics found — emitting Connected")
            _connectionState.value = ConnectionState.Connected(device.name)
        }

        override fun onCharacteristicValue(uuid: UUID, value: ByteArray) {
            handleCharacteristicValue(uuid, value)
        }

        override fun onLibraryNotificationsReady() {
            libraryNotificationsReady = true
            pendingLibraryCommand?.let { bytes ->
                pendingLibraryCommand = null
                bleClient.writeLibraryCommand(bytes)
            }
        }
    }

    init {
        bleClient = BleGattClient(appContext, bleClientListener)
    }

    // ── Helpers ─────────────────────────────────────────────────────────────
    /** Little-endian 2-byte encoding shared by every command/write path. */
    private fun commandId16Bytes(commandId: Int) = byteArrayOf(
        (commandId and 0xFF).toByte(),
        ((commandId shr 8) and 0xFF).toByte()
    )

    private fun parseStatus(value: ByteArray) {
        _status.value = BleProtocol.parseStatus(value, _status.value)
        Log.e(TAG, "parseStatus: updated powerStateName to ${_status.value?.powerStateName}")
    }

    private fun parseNowPlaying(value: ByteArray) {
        _status.value = BleProtocol.parseNowPlaying(value, _status.value)
    }

    private fun parseTrackProgress(value: ByteArray) {
        _status.value = BleProtocol.parseTrackProgress(value, _status.value)
    }

    private fun parseLibraryEntry(value: ByteArray) {
        if (searchMode) {
            BleProtocol.parseLibraryEntry(value, _searchResults.value ?: emptyList())?.let {
                _searchResults.value = it
            }
            return
        }
        if (playlistNameMode) {
            BleProtocol.parseLibraryEntry(value, _playlistNameEntries.value ?: emptyList())?.let {
                _playlistNameEntries.value = it
            }
            return
        }
        BleProtocol.parseLibraryEntry(value, _libraryListing.value)?.let {
            _libraryListing.value = it
        }
    }

    private fun parsePlaylistResult(value: ByteArray) {
        _playlistOpResult.value = BleProtocol.parsePlaylistResult(value)
    }

    private fun handleCharacteristicValue(uuid: UUID, value: ByteArray) {
        when (uuid) {
            BleUuids.STATUS_CHAR -> parseStatus(value)
            BleUuids.NOW_PLAYING_CHAR -> parseNowPlaying(value)
            BleUuids.TRACK_PROGRESS_CHAR -> parseTrackProgress(value)
            BleUuids.LIBRARY_CHAR -> parseLibraryEntry(value)
            BleUuids.PLAYLIST_RESULT_CHAR -> parsePlaylistResult(value)
            else -> Log.w(TAG, "Characteristic update for unknown uuid $uuid")
        }
    }

    // ── Public API ───────────────────────────────────────────────────────────
    fun startScan() {
        discoveredDevices.clear()
        _connectionState.value = ConnectionState.Scanning

        if (!bleClient.startScan()) {
            _connectionState.value = ConnectionState.Error("Bluetooth not available")
        }
    }

    fun stopScan() {
        bleClient.stopScan()
    }

    fun connect(device: BluetoothDevice) {
        if (_connectionState.value is ConnectionState.Connecting && lastDevice?.address == device.address) {
            Log.d(TAG, "Already connecting to ${device.address}, ignoring redundant request")
            return
        }
        stopScan()
        lastDevice = device
        isManualDisconnect = false
        _connectionState.value = ConnectionState.Connecting(device)
        if (!bleClient.connect(device)) {
            Log.e(TAG, "connectGatt returned null — BLUETOOTH_CONNECT permission likely missing")
            _connectionState.value = ConnectionState.Error(
                "Could not start connection.\nGrant Bluetooth permission in Settings and retry."
            )
            return
        }
        // Start timeout watchdog
        mainHandler.postDelayed(connectTimeoutRunnable, connectTimeoutMs)
    }

    @SuppressLint("MissingPermission")
    fun sendCommand(commandId: Int, releaseMs: Int = 0) {
        if (!bleClient.hasCommandCharacteristic()) {
            Log.w(TAG, "sendCommand 0x%04X: cmdChar is null".format(commandId))
            return
        }
        Log.d(TAG, "sendCommand: writing 0x%04X (releaseMs=$releaseMs) to CMD characteristic".format(commandId))
        val bytes = if (releaseMs > 0) {
            commandId16Bytes(commandId) + byteArrayOf(
                (releaseMs and 0xFF).toByte(),
                ((releaseMs shr 8) and 0xFF).toByte()
            )
        } else {
            commandId16Bytes(commandId)
        }
        bleClient.writeCommand(bytes)
    }

    fun disconnect() {
        mainHandler.removeCallbacks(connectTimeoutRunnable)
        isManualDisconnect = true
        lastDevice = null
        stopScan()
        bleClient.disconnect()
        _connectionState.value = ConnectionState.Idle
        _status.value = null
        _selectedViewId.value = null
        _libraryListing.value = emptyList()
        _playlistNameEntries.value = null
        _playlistOpResult.value = null
        _searchResults.value = null
        playlistNameMode = false
        searchMode = false
        libraryNotificationsReady = false
        pendingLibraryCommand = null
    }

    fun setSelectedViewId(id: Int?) {
        _selectedViewId.value = id
    }

    private fun writeLibraryCommand(commandId: Int, param: Int, secondParam: Int = 0) {
        playlistNameMode = false
        searchMode = false
        if (!bleClient.hasLibraryCommandCharacteristic()) {
            Log.w(TAG, "library cmd 0x%04X: libraryCmdChar is null".format(commandId))
            return
        }
        val bytes = commandId16Bytes(commandId) + byteArrayOf(
            (param and 0xFF).toByte(),
            ((param shr 8) and 0xFF).toByte(),
            (secondParam and 0xFF).toByte(),
            ((secondParam shr 8) and 0xFF).toByte()
        )
        if (libraryNotificationsReady) {
            bleClient.writeLibraryCommand(bytes)
        } else {
            pendingLibraryCommand = bytes
            Log.d(TAG, "Queueing library command 0x%04X until library notifications are active".format(commandId))
        }
    }

    fun browseRoot() = writeLibraryCommand(BleProtocol.CMD_BROWSE_REQUEST, BleProtocol.LIB_BROWSE_ROOT)
    fun browseUp() = writeLibraryCommand(BleProtocol.CMD_BROWSE_REQUEST, BleProtocol.LIB_BROWSE_UP)
    fun browseInto(index: Int) = writeLibraryCommand(BleProtocol.CMD_BROWSE_REQUEST, index)
    fun addTrack(index: Int) = writeLibraryCommand(BleProtocol.CMD_ADD_TRACK, index)
    fun addFolder(index: Int) = writeLibraryCommand(BleProtocol.CMD_ADD_FOLDER, index)
    fun replaceWithFolder(index: Int) = writeLibraryCommand(BleProtocol.CMD_REPLACE_WITH_FOLDER, index)
    fun playTrack(index: Int) = writeLibraryCommand(BleProtocol.CMD_PLAY_TRACK, index)
    fun removeTrack(index: Int) = writeLibraryCommand(BleProtocol.CMD_REMOVE_TRACK, index)
    fun moveTrack(from: Int, to: Int) = writeLibraryCommand(BleProtocol.CMD_MOVE_TRACK, from, to)
    fun requestPlaylist() {
        writeLibraryCommand(BleProtocol.CMD_PLAYLIST_REQUEST, 0)
    }

    fun clearQueue() {
        _libraryListing.value = emptyList()
        writeLibraryCommand(BleProtocol.CMD_CLEAR_QUEUE, 0)
    }

    fun seekToPercent(percent: Int) = writeLibraryCommand(BleProtocol.CMD_SEEK_TO_PERCENT, percent)

    fun requestPlaylistNames() {
        _playlistNameEntries.value = null
        // writeLibraryCommand() unconditionally clears playlistNameMode, so it must be
        // set AFTER the write, not before — otherwise the reply gets routed to libraryListing.
        writeLibraryCommand(BleProtocol.CMD_PLAYLIST_LIST_REQUEST, 0)
        playlistNameMode = true
    }

    fun clearPlaylistOpResult() {
        _playlistOpResult.value = null
    }

    private fun writePlaylistCommand(commandId: Int, name: String) {
        if (!bleClient.hasPlaylistCommandCharacteristic()) {
            Log.w(TAG, "playlist cmd 0x%04X: playlistCmdChar is null".format(commandId))
            return
        }
        val fullNameBytes = name.toByteArray(Charsets.UTF_8)
        val nameBytes = fullNameBytes.copyOf(minOf(fullNameBytes.size, 55))
        bleClient.writePlaylistCommand(commandId16Bytes(commandId) + nameBytes)
    }

    fun savePlaylist(name: String) = writePlaylistCommand(BleProtocol.CMD_PLAYLIST_SAVE, name)
    fun overwritePlaylist(name: String) = writePlaylistCommand(BleProtocol.CMD_PLAYLIST_SAVE_OVERWRITE, name)
    fun loadPlaylist(name: String) = writePlaylistCommand(BleProtocol.CMD_PLAYLIST_LOAD, name)
    fun deletePlaylist(name: String) = writePlaylistCommand(BleProtocol.CMD_PLAYLIST_DELETE, name)

    private fun writeSearchCommand(commandId: Int, text: String) {
        _searchResults.value = null
        searchMode = true
        writePlaylistCommand(commandId, text)
    }

    fun searchArtist(text: String) = writeSearchCommand(BleProtocol.CMD_LIBRARY_SEARCH_ARTIST, text)
    fun searchAlbum(text: String) = writeSearchCommand(BleProtocol.CMD_LIBRARY_SEARCH_ALBUM, text)
    fun searchAny(text: String) = writeSearchCommand(BleProtocol.CMD_LIBRARY_SEARCH_ANY, text)
    fun addSearchResult(index: Int) = writeLibraryCommand(BleProtocol.CMD_ADD_SEARCH_RESULT, index)
    fun clearSearchResults() { _searchResults.value = null }

    companion object {
        private const val TAG = "BoardBleManager"
    }
}
