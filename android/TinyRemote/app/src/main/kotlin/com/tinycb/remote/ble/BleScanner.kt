package com.tinycb.remote.ble

import android.annotation.SuppressLint
import android.bluetooth.BluetoothDevice
import android.bluetooth.BluetoothManager
import android.bluetooth.le.BluetoothLeScanner
import android.bluetooth.le.ScanCallback
import android.bluetooth.le.ScanFilter
import android.bluetooth.le.ScanResult
import android.bluetooth.le.ScanSettings
import android.content.Context
import android.os.ParcelUuid

@SuppressLint("MissingPermission")
internal class BleScanner(
    context: Context,
    private val listener: Listener
) {
    internal interface Listener {
        fun onDeviceFound(device: BluetoothDevice)
        fun onScanFailed(errorCode: Int)
    }

    private val bluetoothManager =
        context.applicationContext.getSystemService(Context.BLUETOOTH_SERVICE) as BluetoothManager
    private var scanner: BluetoothLeScanner? = null

    private val callback = object : ScanCallback() {
        override fun onScanResult(callbackType: Int, result: ScanResult) {
            listener.onDeviceFound(result.device)
        }

        override fun onScanFailed(errorCode: Int) {
            listener.onScanFailed(errorCode)
        }
    }

    fun start(): Boolean {
        stop()
        val activeScanner = bluetoothManager.adapter?.bluetoothLeScanner ?: return false
        val filters = listOf(
            ScanFilter.Builder()
                .setServiceUuid(ParcelUuid(BleUuids.SERVICE))
                .build()
        )
        val settings = ScanSettings.Builder()
            .setScanMode(ScanSettings.SCAN_MODE_LOW_LATENCY)
            .build()
        scanner = activeScanner
        activeScanner.startScan(filters, settings, callback)
        return true
    }

    fun stop() {
        scanner?.stopScan(callback)
        scanner = null
    }
}
