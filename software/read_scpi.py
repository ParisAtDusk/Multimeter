import socket
import time
import matplotlib.pyplot as plt

HOST = "192.168.18.60"
PORT = 5025


def scpi_query(sock, cmd):
    sock.sendall((cmd + "\n").encode())
    return sock.recv(1024).decode().strip()


def scpi_write(sock, cmd):
    sock.sendall((cmd + "\n").encode())


def sample_voltage(duration_s=60, interval_s=1):
    timestamps = []
    voltages = []

    with socket.create_connection((HOST, PORT), timeout=5) as sock:
        # Configure measurement
        scpi_write(sock, 'sens:func "VOLT:DC"')
        scpi_write(sock, "sens:volt:rang 2.5")

        start = time.time()

        while time.time() - start < duration_s:
            try:
                value = float(scpi_query(sock, "meas?"))
                elapsed = time.time() - start

                timestamps.append(elapsed)
                voltages.append(value)

                print(f"{elapsed:6.1f}s  {value:.12f} V")

            except Exception as e:
                print(f"Read failed: {e}")

            time.sleep(interval_s)

    return timestamps, voltages


def plot_voltage(timestamps, voltages):
    plt.figure(figsize=(10, 5))
    plt.plot(timestamps, voltages, marker="o")
    plt.grid(True)
    plt.xlabel("Time (s)")
    plt.ylabel("Voltage (V)")
    plt.title("Voltage vs Time")
    plt.tight_layout()
    plt.show()


if __name__ == "__main__":
    t, v = sample_voltage(duration_s=60, interval_s=1)
    plot_voltage(t, v)
