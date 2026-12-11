package com.tinycb.remote.ble

import android.bluetooth.BluetoothGatt
import android.bluetooth.BluetoothGattCharacteristic

internal class GattSession {
    @Volatile var gatt: BluetoothGatt? = null
        private set

    var command: BluetoothGattCharacteristic? = null
        private set
    var libraryCommand: BluetoothGattCharacteristic? = null
        private set
    var playlistCommand: BluetoothGattCharacteristic? = null
        private set

    fun open(gatt: BluetoothGatt) {
        this.gatt = gatt
    }

    fun bindCharacteristics(
        command: BluetoothGattCharacteristic,
        libraryCommand: BluetoothGattCharacteristic?,
        playlistCommand: BluetoothGattCharacteristic?
    ) {
        this.command = command
        this.libraryCommand = libraryCommand
        this.playlistCommand = playlistCommand
    }

    fun isCurrent(gatt: BluetoothGatt): Boolean = this.gatt === gatt

    fun clear() {
        gatt = null
        command = null
        libraryCommand = null
        playlistCommand = null
    }
}
