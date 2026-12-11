package com.tinycb.remote.ble

import android.annotation.SuppressLint
import android.bluetooth.BluetoothGatt
import android.bluetooth.BluetoothGattCharacteristic
import android.bluetooth.BluetoothGattDescriptor
import android.bluetooth.BluetoothStatusCodes
import android.os.Build
import android.util.Log
import java.util.ArrayDeque

@SuppressLint("MissingPermission")
internal class GattOperationQueue(
    private val onLibraryNotificationsReady: () -> Unit
) {
    private sealed interface Operation {
        data class EnableNotifications(
            val characteristic: BluetoothGattCharacteristic
        ) : Operation

        data class Read(val characteristic: BluetoothGattCharacteristic) : Operation
        data class Write(
            val characteristic: BluetoothGattCharacteristic,
            val bytes: ByteArray
        ) : Operation
    }

    private val pending = ArrayDeque<Operation>()
    private var inFlight = false

    fun enableNotifications(characteristic: BluetoothGattCharacteristic): Boolean =
        enqueue(Operation.EnableNotifications(characteristic))

    fun read(characteristic: BluetoothGattCharacteristic): Boolean =
        enqueue(Operation.Read(characteristic))

    fun write(characteristic: BluetoothGattCharacteristic, bytes: ByteArray): Boolean =
        enqueue(Operation.Write(characteristic, bytes))

    fun clear() {
        pending.clear()
        inFlight = false
    }

    fun onDescriptorWrite(
        gatt: BluetoothGatt,
        descriptor: BluetoothGattDescriptor,
        status: Int
    ) {
        if (status == BluetoothGatt.GATT_SUCCESS) {
            Log.i(TAG, "CCCD write confirmed (handle=${descriptor.characteristic?.uuid})")
            if (descriptor.characteristic?.uuid == BleUuids.LIBRARY_CHAR) {
                onLibraryNotificationsReady()
            }
        } else {
            Log.e(TAG, "CCCD write failed status=$status — notifications may not arrive")
        }
        complete(gatt)
    }

    fun onCharacteristicWrite(gatt: BluetoothGatt, status: Int) {
        if (status != BluetoothGatt.GATT_SUCCESS) {
            Log.w(TAG, "Characteristic write failed status=$status")
        }
        complete(gatt)
    }

    fun onCharacteristicRead(gatt: BluetoothGatt, status: Int): Boolean {
        if (status != BluetoothGatt.GATT_SUCCESS) {
            Log.w(TAG, "Characteristic read failed status=$status")
        }
        complete(gatt)
        return status == BluetoothGatt.GATT_SUCCESS
    }

    fun activeGatt(gatt: BluetoothGatt) {
        startNext(gatt)
    }

    private fun enqueue(operation: Operation): Boolean {
        pending.addLast(operation)
        return true
    }

    private fun complete(gatt: BluetoothGatt) {
        if (!inFlight) return
        inFlight = false
        startNext(gatt)
    }

    private fun startNext(gatt: BluetoothGatt) {
        if (inFlight) return
        val operation = pending.pollFirst() ?: return
        inFlight = true

        val started = when (operation) {
            is Operation.EnableNotifications -> enableNotifications(gatt, operation.characteristic)
            is Operation.Read -> gatt.readCharacteristic(operation.characteristic)
            is Operation.Write -> writeCharacteristic(gatt, operation.characteristic, operation.bytes)
        }

        if (!started) {
            Log.e(TAG, "Could not start GATT operation: $operation")
            complete(gatt)
        }
    }

    private fun enableNotifications(
        gatt: BluetoothGatt,
        characteristic: BluetoothGattCharacteristic
    ): Boolean {
        val descriptor = characteristic.getDescriptor(BleUuids.CCCD) ?: return false
        if (!gatt.setCharacteristicNotification(characteristic, true)) return false

        return if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.TIRAMISU) {
            gatt.writeDescriptor(
                descriptor,
                BluetoothGattDescriptor.ENABLE_NOTIFICATION_VALUE
            ) == BluetoothStatusCodes.SUCCESS
        } else {
            @Suppress("DEPRECATION")
            descriptor.value = BluetoothGattDescriptor.ENABLE_NOTIFICATION_VALUE
            @Suppress("DEPRECATION")
            gatt.writeDescriptor(descriptor)
        }
    }

    private fun writeCharacteristic(
        gatt: BluetoothGatt,
        characteristic: BluetoothGattCharacteristic,
        bytes: ByteArray
    ): Boolean = if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.TIRAMISU) {
        gatt.writeCharacteristic(
            characteristic,
            bytes,
            BluetoothGattCharacteristic.WRITE_TYPE_NO_RESPONSE
        ) == BluetoothStatusCodes.SUCCESS
    } else {
        @Suppress("DEPRECATION")
        characteristic.value = bytes
        @Suppress("DEPRECATION")
        characteristic.writeType = BluetoothGattCharacteristic.WRITE_TYPE_NO_RESPONSE
        @Suppress("DEPRECATION")
        gatt.writeCharacteristic(characteristic)
    }

    companion object {
        private const val TAG = "GattOperationQueue"
    }
}
