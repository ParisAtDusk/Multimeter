import csv
import math
import socket
import time
import matplotlib.pyplot as plt

DMM_HOST, DMM_PORT = "192.168.1.21", 5025
GEN_HOST, GEN_PORT = "192.168.1.14", 5025
SCOPE_HOST, SCOPE_PORT = "192.168.1.20", 5555

VPP = 5
START_FREQ = 1
STOP_FREQ = 1_000_000
POINTS_PER_DECADE = 20
SETTLE_TIME = 1.5
CSV_FILE = "sweep.csv"


def scpi_write(sock, cmd):
    sock.sendall((cmd + "\n").encode())


def scpi_query(sock, cmd):
    sock.sendall((cmd + "\n").encode())
    timeout_expiry = time.time() + 2.0
    while time.time() < timeout_expiry:
        data = sock.recv(1024).decode().strip()
        if data:
            return data
        time.sleep(0.05)
    raise TimeoutError(f"Instrument failed to respond to: {cmd}")


def get_sweep_points(start, stop, points_per_decade):
    decades = math.log10(stop) - math.log10(start)
    num_points = int(round(decades * points_per_decade)) + 1
    return [start * (10 ** (i / points_per_decade)) for i in range(num_points)]


def run_sweep():
    freq_list = get_sweep_points(START_FREQ, STOP_FREQ, POINTS_PER_DECADE)
    freqs, dmm_volts, ch1_volts, ch2_volts = [], [], [], []

    with socket.create_connection((DMM_HOST, DMM_PORT), timeout=5) as dmm, \
         socket.create_connection((GEN_HOST, GEN_PORT), timeout=5) as gen, \
         socket.create_connection((SCOPE_HOST, SCOPE_PORT), timeout=5) as scope:

        print("DMM IDN:", scpi_query(dmm, "*IDN?"))
        print("GEN IDN:", scpi_query(gen, "*IDN?"))
        print("SCOPE IDN:", scpi_query(scope, "*IDN?"))

        scpi_write(dmm, 'sens:func "VOLT:AC"')
        time.sleep(1)
        scpi_write(dmm, "sens:volt:rang 10")

        scpi_write(gen, "*RST")
        scpi_write(gen, ":SOUR1:FUNC SIN")
        scpi_write(gen, f":SOUR1:VOLT {VPP}")
        scpi_write(gen, ":SOUR1:VOLT:OFFS 0")
        scpi_write(gen, ":OUTP1 ON")

        scpi_write(scope, ":MEASure:ITEM VRMS,CHANnel1")
        scpi_write(scope, ":MEASure:ITEM VRMS,CHANnel2")

        time.sleep(1.5)

        print(f"\n{'Freq (Hz)':<12}{'DMM Vrms':<12}{'CH1 Vrms':<12}{'CH2 Vrms':<12}")
        print("-" * 50)

        try:
            for f in freq_list:
                scpi_write(gen, f":SOUR1:FREQ {f}")

                period = 1.0 / f
                time_scale = (period * 3.0) / 12.0
                scpi_write(scope, f":TIMebase:MAIN:SCALe {time_scale}")
                
                if f < 2:
                    time.sleep(10)
                    try:
                        scpi_query(dmm, "meas?")
                        scpi_query(scope, ":MEASure:ITEM? VRMS,CHANnel1")
                        scpi_query(scope, ":MEASure:ITEM? VRMS,CHANnel2")
                    except Exception:
                        pass
                elif f < 100:
                    time.sleep(SETTLE_TIME * 2.5)
                else:
                    time.sleep(SETTLE_TIME)

                try:
                    v_dmm = float(scpi_query(dmm, "meas?"))
                except Exception:
                    v_dmm = float("nan")

                try:
                    res_ch1 = scpi_query(scope, ":MEASure:ITEM? VRMS,CHANnel1")
                    v_ch1 = float(res_ch1)
                    if v_ch1 > 9e36:
                        v_ch1 = float("nan")
                except Exception:
                    v_ch1 = float("nan")

                try:
                    res_ch2 = scpi_query(scope, ":MEASure:ITEM? VRMS,CHANnel2")
                    v_ch2 = float(res_ch2)
                    if v_ch2 > 9e36:
                        v_ch2 = float("nan")
                except Exception:
                    v_ch2 = float("nan")

                print(f"{f:<12.1f}{v_dmm:<12.4f}{v_ch1:<12.4f}{v_ch2:<12.4f}")

                freqs.append(f)
                dmm_volts.append(v_dmm)
                ch1_volts.append(v_ch1)
                ch2_volts.append(v_ch2)

        finally:
            scpi_write(gen, ":OUTP1 OFF")

    return freqs, dmm_volts, ch1_volts, ch2_volts


def save_csv(freqs, dmm, ch1, ch2):
    with open(CSV_FILE, "w", newline="") as f:
        w = csv.writer(f)
        w.writerow(["Frequency_Hz", "DMM_Vrms", "CH1_Vrms", "CH2_Vrms"])
        w.writerows(zip(freqs, dmm, ch1, ch2))
    print(f"\nSaved data to {CSV_FILE}")


def plot_response(freqs, dmm, ch1, ch2):
    plt.figure(figsize=(10, 6))
    plt.semilogx(freqs, dmm, marker="o", label="DMM")
    plt.semilogx(freqs, ch1, marker="s", label="Scope CH1")
    plt.semilogx(freqs, ch2, marker="^", label="Scope CH2")
    plt.grid(True, which="both", linestyle="--", alpha=0.7)
    plt.xlabel("Frequency (Hz)")
    plt.ylabel("Voltage (Vrms)")
    plt.title("Frequency Response")
    plt.legend()
    plt.tight_layout()
    plt.show()


if __name__ == "__main__":
    f, vdmm, vch1, vch2 = run_sweep()
    save_csv(f, vdmm, vch1, vch2)
    plot_response(f, vdmm, vch1, vch2)
