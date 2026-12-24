"""Exercise the local measurement link across two address spaces."""
import subprocess
import sys

plugin_run = len(sys.argv) == 4
receive_mode = "--receive-tone" if plugin_run else "--receive"
sender = [sys.argv[2], sys.argv[3], "--linked-tone"] if plugin_run else [sys.argv[1], "--send"]
with subprocess.Popen([sys.argv[1], receive_mode], stdout=subprocess.PIPE, text=True) as receiver:
    if receiver.stdout.readline().strip() != "READY":
        sys.exit("Receiver did not start")
    subprocess.run(sender, check=True, timeout=25)
    output, _ = receiver.communicate(timeout=15)
    print(output, end="")
    sys.exit(receiver.returncode)

