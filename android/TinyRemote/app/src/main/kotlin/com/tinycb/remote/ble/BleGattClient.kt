package com.tinycb.remote.ble

import android.annotation.SuppressLint
import android.bluetooth.BluetoothDevice
import android.bluetooth.BluetoothGatt
import android.bluetooth.BluetoothGattCallback
import android.bluetooth.BluetoothGattCharacteristic
import android.bluetooth.BluetoothGattDescriptor
import android.bluetooth.BluetoothProfile
import android.content.Context
import android.os.Handler
import android.os.Looper
import android.util.Log
import java.util.UUID

/**
 * Coordinates Android scan and GATT callbacks. Scanning, active-characteristic
 * state, and serialized operations are owned by focused transport helpers.
 * Protocol interpretation and reconnect policy remain in [BoardBleManager].
 */
@SuppressLint("MissingPermission")
internal class BleGattClient(
    context: Context,
    private val listener: Listener
) {
    internal interface Listener {
        fun onDeviceFound(device: BluetoothDevice)
        fun onScanFailed(errorCode: Int)
        fun onConnected()
        fun onDisconnected(status: Int, wasSuccessful: Boolean)
        fun onServicesReady(device: BluetoothDevice)
        fun onCharacteristicValue(uuid: UUID, value: ByteArray)
        fun onLibraryNotificationsReady()
    }

    private val appContext = context.applicationContext
    private val session = GattSession()
    private val operationQueue = GattOperationQueue(listener::onLibraryNotificationsReady)
    private val scanner = BleScanner(context, object : BleScanner.Listener {
        override fun onDeviceFound(device: BluetoothDevice) = listener.onDeviceFound(device)
        override fun onScanFailed(errorCode: Int) = listener.onScanFailed(errorCode)
    })
    private val mainHandler = Handler(Looper.getMainLooper())

    private val gattCallback = object : BluetoothGattCallback() {
        override fun onConnectionStateChange(gatt: BluetoothGatt, status: Int, newState: Int) {
            when (newState) {
                BluetoothProfile.STATE_CONNECTED -> {
                    Log.i(TAG, "GATT connected (status=$status). Requesting MTU…")
                    listener.onConnected()
                    gatt.requestMtu(512)
                }
                BluetoothProfile.STATE_DISCONNECTED -> {
                    Log.w(TAG, "GATT disconnected (status=$status)")
                    gatt.close()
                    session.clear()
                    operationQueue.clear()
                    listener.onDisconnected(
                        status,
                        status == BluetoothGatt.GATT_SUCCESS
                    )
                }
            }
        }

        override fun onMtuChanged(gatt: BluetoothGatt, mtu: Int, status: Int) {
            if (status == BluetoothGatt.GATT_SUCCESS) {
                Log.i(TAG, "MTU negotiated: $mtu bytes")
            } else {
                Log.w(TAG, "MTU negotiation failed (status=$status); using the default MTU")
            }
            gatt.discoverServices()
        }

        override fun onServicesDiscovered(gatt: BluetoothGatt, status: Int) {
            if (status != BluetoothGatt.GATT_SUCCESS) {
                Log.e(TAG, "Service discovery failed: $status")
                return
            }
            val service = gatt.getService(BleUuids.SERVICE)
            if (service == null) {
                Log.e(TAG, "TinyControlBoard service not found — UUIDs: ${gatt.services.map { it.uuid }}")
                return
            }

            logCharacteristics(service.characteristics)
            val command = service.getCharacteristic(BleUuids.CMD_CHAR)
            if (command == null) {
                Log.e(TAG, "CMD characteristic missing — refreshing GATT cache")
                refreshGattCache(gatt)
                gatt.discoverServices()
                return
            }
            val statusChar = service.getCharacteristic(BleUuids.STATUS_CHAR) ?: run {
                Log.e(TAG, "Status characteristic missing")
                return
            }
            val nowPlaying = service.getCharacteristic(BleUuids.NOW_PLAYING_CHAR)
            val trackProgress = service.getCharacteristic(BleUuids.TRACK_PROGRESS_CHAR)
            val library = service.getCharacteristic(BleUuids.LIBRARY_CHAR)
            val playlistResult = service.getCharacteristic(BleUuids.PLAYLIST_RESULT_CHAR)
            val libraryCommand = service.getCharacteristic(BleUuids.LIBRARY_CMD_CHAR)
            val playlistCommand = service.getCharacteristic(BleUuids.PLAYLIST_CMD_CHAR)

            warnIfMissing(nowPlaying, "Now-playing characteristic", "track display unavailable")
            warnIfMissing(trackProgress, "Track-progress characteristic", "progress bar unavailable")
            warnIfMissing(library, "Library characteristic", "library browse unavailable")
            warnIfMissing(playlistResult, "Playlist-result characteristic", "playlist feedback unavailable")
            warnIfMissing(libraryCommand, "Library-cmd characteristic", "library browse unavailable")
            warnIfMissing(playlistCommand, "Playlist-cmd characteristic", "playlist management unavailable")

            session.bindCharacteristics(command, libraryCommand, playlistCommand)
            listener.onServicesReady(gatt.device)

            operationQueue.clear()
            listOfNotNull(statusChar, nowPlaying, trackProgress, library, playlistResult)
                .forEach(operationQueue::enableNotifications)
            operationQueue.activeGatt(gatt)

            mainHandler.postDelayed({
                listOfNotNull(statusChar, nowPlaying, trackProgress)
                    .forEach(operationQueue::read)
                operationQueue.activeGatt(gatt)
            }, 1000L)
        }

        override fun onDescriptorWrite(
            gatt: BluetoothGatt,
            descriptor: BluetoothGattDescriptor,
            status: Int
        ) = operationQueue.onDescriptorWrite(gatt, descriptor, status)

        override fun onCharacteristicWrite(
            gatt: BluetoothGatt,
            characteristic: BluetoothGattCharacteristic,
            status: Int
        ) = operationQueue.onCharacteristicWrite(gatt, status)

        override fun onCharacteristicChanged(
            gatt: BluetoothGatt,
            characteristic: BluetoothGattCharacteristic,
            value: ByteArray
        ) {
            Log.d(TAG, "onCharacteristicChanged: uuid=${characteristic.uuid} bytes=${value.size}")
            listener.onCharacteristicValue(characteristic.uuid, value)
        }

        @Suppress("DEPRECATION", "OVERRIDE_DEPRECATION")
        override fun onCharacteristicChanged(
            gatt: BluetoothGatt,
            characteristic: BluetoothGattCharacteristic
        ) {
            val value = characteristic.value ?: run {
                Log.w(TAG, "onCharacteristicChanged: value is null for ${characteristic.uuid}")
                return
            }
            listener.onCharacteristicValue(characteristic.uuid, value)
        }

        override fun onCharacteristicRead(
            gatt: BluetoothGatt,
            characteristic: BluetoothGattCharacteristic,
            value: ByteArray,
            status: Int
        ) {
            if (operationQueue.onCharacteristicRead(gatt, status)) {
                Log.d(TAG, "onCharacteristicRead: uuid=${characteristic.uuid} bytes=${value.size}")
                listener.onCharacteristicValue(characteristic.uuid, value)
            }
        }

        @Suppress("DEPRECATION", "OVERRIDE_DEPRECATION")
        override fun onCharacteristicRead(
            gatt: BluetoothGatt,
            characteristic: BluetoothGattCharacteristic,
            status: Int
        ) {
            if (!operationQueue.onCharacteristicRead(gatt, status)) return
            val value = characteristic.value ?: run {
                Log.w(TAG, "onCharacteristicRead: value is null for ${characteristic.uuid}")
                return
            }
            listener.onCharacteristicValue(characteristic.uuid, value)
        }
    }

    fun startScan(): Boolean = scanner.start()

    fun stopScan() = scanner.stop()

    fun connect(device: BluetoothDevice): Boolean {
        val gatt = device.connectGatt(
            appContext,
            false,
            gattCallback,
            BluetoothDevice.TRANSPORT_LE
        ) ?: return false
        session.open(gatt)
        operationQueue.clear()
        return true
    }

    fun disconnect() {
        session.gatt?.disconnect()
        close()
    }

    fun close() {
        session.gatt?.close()
        session.clear()
        operationQueue.clear()
    }

    fun writeCommand(bytes: ByteArray): Boolean =
        write(session.command, bytes)

    fun writeLibraryCommand(bytes: ByteArray): Boolean =
        write(session.libraryCommand, bytes)

    fun writePlaylistCommand(bytes: ByteArray): Boolean =
        write(session.playlistCommand, bytes)

    fun hasLibraryCommandCharacteristic(): Boolean = session.libraryCommand != null

    fun hasPlaylistCommandCharacteristic(): Boolean = session.playlistCommand != null

    fun hasCommandCharacteristic(): Boolean = session.command != null

    private fun write(characteristic: BluetoothGattCharacteristic?, bytes: ByteArray): Boolean {
        val activeCharacteristic = characteristic ?: return false
        val gatt = session.gatt ?: run {
            Log.w(TAG, "Write to ${activeCharacteristic.uuid}: no active GATT")
            return false
        }
        operationQueue.write(activeCharacteristic, bytes)
        operationQueue.activeGatt(gatt)
        return true
    }

    private fun logCharacteristics(characteristics: List<BluetoothGattCharacteristic>) {
        Log.i(TAG, "Service found with ${characteristics.size} characteristics:")
        characteristics.forEach { characteristic ->
            Log.i(TAG, "  uuid=${characteristic.uuid} props=${characteristic.properties}")
        }
    }

    private fun warnIfMissing(
        characteristic: BluetoothGattCharacteristic?,
        name: String,
        consequence: String
    ) {
        if (characteristic == null) Log.w(TAG, "$name not found — $consequence")
    }

    private fun refreshGattCache(gatt: BluetoothGatt) {
        try {
            val method = gatt.javaClass.getMethod("refresh")
            val result = method.invoke(gatt) as Boolean
            Log.i(TAG, "BluetoothGatt.refresh() = $result — stale service cache cleared")
        } catch (error: Exception) {
            Log.w(TAG, "BluetoothGatt.refresh() unavailable: ${error.message}")
        }
    }

    companion object {
        private const val TAG = "BleGattClient"
    }
}
