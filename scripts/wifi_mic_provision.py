#!/usr/bin/env python3
"""Provision C152 Wi-Fi audio without logging credentials or device identity."""

import argparse
import base64
import getpass
import json
import os
from pathlib import Path
import secrets
import socket
import stat
import subprocess
import sys
import time

import serial


def local_paths():
    support = Path.home() / "Library" / "Application Support" / "C152WirelessMic"
    return support, support / "bridge.json"


def write_private(path, data):
    path.parent.mkdir(mode=0o700, parents=True, exist_ok=True)
    temporary = path.with_name(path.name + ".partial")
    try:
        descriptor = os.open(str(temporary), os.O_WRONLY | os.O_CREAT | os.O_TRUNC, 0o600)
        with os.fdopen(descriptor, "w", encoding="utf-8") as output:
            json.dump(data, output, separators=(",", ":"))
            output.write("\n")
        os.replace(temporary, path)
        os.chmod(path, stat.S_IRUSR | stat.S_IWUSR)
    finally:
        try:
            temporary.unlink()
        except FileNotFoundError:
            pass


def open_provisioning_serial(port, serial_factory=serial.Serial, sleep=time.sleep):
    connection = serial_factory(baudrate=115200, timeout=0.25, write_timeout=2)
    connection.dtr = False
    connection.rts = False
    connection.port = port
    connection.open()
    sleep(4.0)
    return connection


def wifi_interface_ipv4(run=subprocess.run):
    hardware = run(
        ["/usr/sbin/networksetup", "-listallhardwareports"],
        text=True,
        capture_output=True,
        check=True,
    ).stdout
    interface = None
    for block in hardware.split("\n\n"):
        lines = block.splitlines()
        if not any(line in ("Hardware Port: Wi-Fi", "Hardware Port: AirPort") for line in lines):
            continue
        interface = next(
            (line.removeprefix("Device: ") for line in lines if line.startswith("Device: ")),
            None,
        )
        break
    if not interface:
        raise RuntimeError("wifi_interface_missing")
    address = run(
        ["/usr/sbin/ipconfig", "getifaddr", interface],
        text=True,
        capture_output=True,
        check=True,
    ).stdout.strip()
    if not address:
        raise RuntimeError("wifi_ipv4_missing")
    return address


def transact(port, request):
    encoded = json.dumps(request, separators=(",", ":")).encode("utf-8") + b"\n"
    with open_provisioning_serial(port) as connection:
        connection.reset_input_buffer()
        connection.write(encoded)
        connection.flush()
        deadline = time.monotonic() + 8
        while time.monotonic() < deadline:
            line = connection.readline()
            if not line:
                continue
            try:
                response = json.loads(line)
            except (UnicodeDecodeError, json.JSONDecodeError):
                continue
            if isinstance(response, dict) and "ok" in response:
                return response
    raise RuntimeError("provision_timeout")


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("port")
    arguments = parser.parse_args()
    if not arguments.port.startswith("/dev/cu."):
        raise SystemExit("refusing non-/dev/cu.* port")

    ssid = input("Wi-Fi SSID: ").strip()
    password = getpass.getpass("Wi-Fi password: ")
    if not (1 <= len(ssid.encode()) <= 32 and 1 <= len(password.encode()) <= 64):
        raise SystemExit("SSID or password length is invalid")

    host = wifi_interface_ipv4()
    port = 49520
    network_key = secrets.token_bytes(32)
    loopback_key = secrets.token_bytes(32)
    request = {
        "op": "provision",
        "ssid": ssid,
        "password": password,
        "host": host,
        "port": port,
        "network_key": base64.b64encode(network_key).decode("ascii"),
    }
    support, config_path = local_paths()
    try:
        response = transact(arguments.port, request)
        if response.get("ok") is not True:
            raise RuntimeError(str(response.get("error", "provision_failed")))
        config = {
            "listenPort": port,
            "networkKeyBase64": base64.b64encode(network_key).decode("ascii"),
            "loopbackKeyBase64": base64.b64encode(loopback_key).decode("ascii"),
            "recoveryMarkerPath": str(support / "input-recovery.json"),
        }
        write_private(config_path, config)
        print("C152 Wi-Fi audio provisioning succeeded; local bridge config mode=0600")
    except Exception as error:
        try:
            config_path.unlink()
        except FileNotFoundError:
            pass
        print("C152 Wi-Fi audio provisioning failed: " + str(error), file=sys.stderr)
        raise SystemExit(1)
    finally:
        password = ""
        request.clear()


if __name__ == "__main__":
    main()
