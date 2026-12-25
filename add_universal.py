#!/usr/bin/env python3
"""Adds IR -> Universal Remotes to a Bruce fork. Run from the repo root."""
import pathlib
import sys
import urllib.request

BASE = ("https://raw.githubusercontent.com/flipperdevices/flipperzero-firmware/"
        "dev/applications/main/infrared/resources/infrared/assets/")
FILES = {"UNI_TV": "tv.ir", "UNI_AC": "ac.ir",
         "UNI_AUDIO": "audio.ir", "UNI_PROJECTOR": "projector.ir"}

HEADER = """#ifndef __UNIVERSAL_REMOTES_H__
#define __UNIVERSAL_REMOTES_H__

void universalRemotes();

#endif
"""

SOURCE = r"""#include "custom_ir.h"
#include "TV-B-Gone.h" // checkIrTxPin()
#include "core/display.h"
#include "universal_data.h"
#include "universal_remotes.h"
#include <vector>

// Reads one line from the embedded text and moves the cursor forward
static bool nextLine(const char *&p, String &line) {
    if (*p == '\0') return false;
    const char *end = strchr(p, '\n');
    size_t len = end ? (size_t)(end - p) : strlen(p);
    line = "";
    line.concat(p, len);
    line.trim();
    p += len + (end ? 1 : 0);
    return true;
}

static String valueOf(const String &line) {
    String v = line.substring(line.indexOf(':') + 1);
    v.trim();
    return v;
}

static bool stopPressed() {
    bool stop = check(EscPress);
    stop = check(SelPress) || stop;
    stop = check(NextPress) || stop;
    stop = check(PrevPress) || stop;
    return stop;
}

// Sends every code in the library that has this button name
static void sendButton(const char *data, const String &button) {
    int total = 0;
    String line;
    const char *p = data;
    while (nextLine(p, line)) {
        if (line.startsWith("name:") && valueOf(line) == button) total++;
    }

    checkIrTxPin();
    stopPressed(); // drop the press that selected the button
    drawMainBorder();

    IRCode code;
    bool match = false;
    int sent = 0;
    p = data;
    while (true) {
        bool more = nextLine(p, line);
        if (!more || line.startsWith("#") || line.startsWith("name:")) {
            if (match) {
                progressHandler(++sent, total, button + " - press to stop");
                sendIRCommand(&code, true);
                match = false;
                delay(100);
                if (stopPressed()) break;
            }
            code = IRCode();
            if (!more) break;
        }
        if (line.startsWith("name:")) match = valueOf(line) == button;
        else if (line.startsWith("type:")) code.type = valueOf(line);
        else if (line.startsWith("protocol:")) code.protocol = valueOf(line);
        else if (line.startsWith("address:")) code.address = valueOf(line);
        else if (line.startsWith("command:")) code.command = valueOf(line);
        else if (line.startsWith("frequency:")) code.frequency = valueOf(line).toInt();
        else if (line.startsWith("data:")) code.data = valueOf(line);
    }
}

static void buttonMenu(const char *data, const char *title) {
    std::vector<String> names;
    String line;
    const char *p = data;
    while (nextLine(p, line)) {
        if (!line.startsWith("name:")) continue;
        String name = valueOf(line);
        bool known = false;
        for (auto &n : names) known = known || n == name;
        if (!known) names.push_back(name);
    }

    int idx = 0;
    while (true) {
        bool picked = false;
        options = {};
        for (auto &name : names) {
            options.push_back({name, [data, name, &picked]() {
                                   picked = true;
                                   sendButton(data, name);
                               }});
        }
        options.push_back({"Back", []() {}});
        idx = loopOptions(options, MENU_TYPE_REGULAR, title, idx);
        if (!picked) break;
    }
}

void universalRemotes() {
    int idx = 0;
    while (true) {
        bool picked = false;
        options = {
            {"TV",        [&]() { picked = true; buttonMenu(UNI_TV, "TV"); }              },
            {"AC",        [&]() { picked = true; buttonMenu(UNI_AC, "AC"); }              },
            {"Audio",     [&]() { picked = true; buttonMenu(UNI_AUDIO, "Audio"); }        },
            {"Projector", [&]() { picked = true; buttonMenu(UNI_PROJECTOR, "Projector"); }},
            {"Back",      []() {}                                                         },
        };
        idx = loopOptions(options, MENU_TYPE_REGULAR, "Universal", idx);
        if (!picked) break;
    }
}
"""


def main():
    ir = pathlib.Path("src/modules/ir")
    menu = pathlib.Path("src/core/menu_items/IRMenu.cpp")
    if not menu.exists():
        sys.exit("Run this from the root of your Bruce fork.")

    text = menu.read_text(encoding="utf-8")
    if "universalRemotes" not in text:
        include = '#include "modules/ir/custom_ir.h"\n'
        anchor = '        {"Custom IR",'
        if include not in text or anchor not in text:
            sys.exit("IRMenu.cpp looks different in your fork. Nothing was changed.")
        text = text.replace(include, include + '#include "modules/ir/universal_remotes.h"\n', 1)
        text = text.replace(anchor, '        {"Universal Remotes", universalRemotes},\n' + anchor, 1)
    else:
        text = None

    data = ["#pragma once", "// Universal remote libraries from flipperzero-firmware"]
    for symbol, name in FILES.items():
        print("Downloading", name)
        with urllib.request.urlopen(BASE + name, timeout=60) as r:
            body = r.read().decode("utf-8")
        if ')IRDATA"' in body:
            sys.exit(name + " has unexpected content.")
        data.append(f'static const char {symbol}[] = R"IRDATA({body})IRDATA";')

    (ir / "universal_data.h").write_text("\n".join(data) + "\n", encoding="utf-8")
    (ir / "universal_remotes.h").write_text(HEADER, encoding="utf-8")
    (ir / "universal_remotes.cpp").write_text(SOURCE, encoding="utf-8")
    if text is not None:
        menu.write_text(text, encoding="utf-8")
    print("Done. Now run: pio run -e m5stack-sticks3")


if __name__ == "__main__":
    main()
