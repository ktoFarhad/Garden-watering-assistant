# Rebuilds web_ui.h from web_ui.html (gzip-compressed page for the ESP32).
# Run after editing web_ui.html:   python make_web_ui.py
import gzip, os
here = os.path.dirname(os.path.abspath(__file__))
html = open(os.path.join(here, "web_ui.html"), "rb").read()
gz = gzip.compress(html, 9, mtime=0)
rows = []
for i in range(0, len(gz), 16):
    rows.append("  " + ", ".join("0x%02x" % b for b in gz[i:i + 16]))
out = ("#pragma once\n#include <Arduino.h>\n\n"
       "// GENERATED from web_ui.html by make_web_ui.py - do not edit by hand.\n"
       "// page %d bytes -> %d bytes gzip\n"
       "const size_t INDEX_HTML_GZ_LEN = %d;\n"
       "const uint8_t INDEX_HTML_GZ[] PROGMEM = {\n%s\n};\n") % (len(html), len(gz), len(gz), ",\n".join(rows))
open(os.path.join(here, "web_ui.h"), "w").write(out)
print("web_ui.h written:", len(html), "->", len(gz), "bytes")
