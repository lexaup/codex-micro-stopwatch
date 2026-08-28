#!/usr/bin/env python3

import unittest

import wifi_mic_provision


class FakeSerial:
    def __init__(self, *, baudrate, timeout, write_timeout):
        self.events = [("construct", baudrate, timeout, write_timeout)]
        self._dtr = None
        self._rts = None
        self.port = None

    @property
    def dtr(self):
        return self._dtr

    @dtr.setter
    def dtr(self, value):
        self._dtr = value
        self.events.append(("dtr", value))

    @property
    def rts(self):
        return self._rts

    @rts.setter
    def rts(self, value):
        self._rts = value
        self.events.append(("rts", value))

    def open(self):
        self.events.append(("open", self.port))


class ProvisioningSerialTests(unittest.TestCase):
    def test_disables_reset_lines_before_opening_and_waits_for_firmware(self):
        waits = []
        connection = wifi_mic_provision.open_provisioning_serial(
            "/dev/cu.test",
            serial_factory=FakeSerial,
            sleep=waits.append,
        )

        self.assertEqual(
            connection.events,
            [
                ("construct", 115200, 0.25, 2),
                ("dtr", False),
                ("rts", False),
                ("open", "/dev/cu.test"),
            ],
        )
        self.assertEqual(waits, [4.0])

    def test_uses_the_physical_wifi_ipv4_address_for_the_audio_destination(self):
        events = []

        class Result:
            def __init__(self, stdout):
                self.stdout = stdout

        def run(arguments, **kwargs):
            events.append(arguments)
            if arguments[-1] == "-listallhardwareports":
                return Result("Hardware Port: Wi-Fi\nDevice: en7\nEthernet Address: redacted\n")
            return Result("192.0.2.25\n")

        address = wifi_mic_provision.wifi_interface_ipv4(run=run)

        self.assertEqual(address, "192.0.2.25")
        self.assertEqual(
            events,
            [
                ["/usr/sbin/networksetup", "-listallhardwareports"],
                ["/usr/sbin/ipconfig", "getifaddr", "en7"],
            ],
        )


if __name__ == "__main__":
    unittest.main()
