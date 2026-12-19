"""Request the matched native ARM64 macOS simulator test configuration."""
import re
from pathlib import Path

p = Path(".config")
text = p.read_text()
options = {
    "HOST_ARM64": "y", "HOST_X86_64": "n", "HOST_X86": "n", "HOST_ARM": "n",
    "SIM_TOOLCHAIN_CLANG": "y", "SIM_TOOLCHAIN_GCC": "n", "SIM_M32": "n",
    "SIM_UART_NUMBER": "1", "SIM_UART_PTY": "y",
    "SIM_UART0_NAME": '"/dev/ttyNXRSReview"',
    "EXAMPLES_HELLO": "y", "EXAMPLES_HELLO_PROGNAME": '"hwcheck"',
    "COVERAGE_ALL": "n", "COVERAGE_TOOLCHAIN": "n", "SYSTEM_GCOV": "n",
    "HAVE_CXXINITIALIZE": "n",
}
for key, value in options.items():
    text = re.sub(r"^(?:CONFIG_" + key + r"=.*|# CONFIG_" + key +
                  r" is not set)\n", "", text, flags=re.M)
    text += ("\n# CONFIG_" + key + " is not set\n" if value == "n"
             else "\nCONFIG_" + key + "=" + value + "\n")
p.write_text(text)
