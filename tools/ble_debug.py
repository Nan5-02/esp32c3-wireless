#!/usr/bin/python3

import asyncio

from bleak import BleakScanner


async def main():
    print("扫描 BLE 广播设备（8 秒）...")
    devices = await BleakScanner.discover(timeout=8.0, return_adv=True)

    for device, advertisement in devices.values():
        name = device.name or "<无名称>"
        uuids = advertisement.service_uuids

        print(f"设备: {name}")
        print(f"地址: {device.address}")
        print(f"RSSI: {advertisement.rssi} dBm")
        print(f"Service UUID: {uuids}")
        print("---")


if __name__ == "__main__":
    asyncio.run(main())
