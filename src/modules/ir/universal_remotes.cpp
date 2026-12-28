#include "universal_remotes.h"
#include "universal_ir_codes.h" // the generated data table — put this in src/modules/ir/

#include "core/display.h"
#include "core/mykeyboard.h"
#include "modules/ir/custom_ir.h"

// ============================================================================
// Calls straight into your existing custom_ir.cpp send functions.
//
// address/command are kept as the exact hex-byte strings Flipper's format
// uses (e.g. "07 00 00 00"), which is exactly what sendNECCommand(),
// sendNECextCommand(), sendRC5Command(), sendRC6Command(),
// sendSamsungCommand() and sendSonyCommand() already parse themselves
// (strtoul on substring(0,2) for the single-byte protocols; the full
// space-separated hex string for NECext/Sony, which they un-swap/reverse
// internally). No re-encoding needed — confirmed against your custom_ir.cpp.
//
// hideDefaultUI=true suppresses their own "Sending.." text line since this
// screen draws its own progress UI.
// ============================================================================

static void sendUniversalIRCode(uint8_t protocol, const char *addressStr, const char *commandStr) {
    String address(addressStr);
    String command(commandStr);
    switch (protocol) {
        case IR_NEC: sendNECCommand(address, command, true); break;
        case IR_NECEXT: sendNECextCommand(address, command, true); break;
        case IR_SIRC: sendSonyCommand(address, command, 12, true); break;
        case IR_SIRC15: sendSonyCommand(address, command, 15, true); break;
        case IR_SIRC20: sendSonyCommand(address, command, 20, true); break;
        case IR_SAMSUNG32: sendSamsungCommand(address, command, true); break;
        case IR_RC5:
        case IR_RC5X: sendRC5Command(address, command, true); break; // your dispatcher treats RC5X the same
        case IR_RC6: sendRC6Command(address, command, true); break;
    }
}

static const char *protocolName(uint8_t protocol) {
    switch (protocol) {
        case IR_NEC: return "NEC";
        case IR_NECEXT: return "NECext";
        case IR_SIRC: return "SIRC";
        case IR_SIRC15: return "SIRC15";
        case IR_SIRC20: return "SIRC20";
        case IR_SAMSUNG32: return "Samsung32";
        case IR_RC5: return "RC5";
        case IR_RC5X: return "RC5X";
        case IR_RC6: return "RC6";
        default: return "?";
    }
}

// ============================================================================
// CATEGORY TABLE
// ============================================================================

struct UniversalCategory {
    const char *label;
    const UniversalIRCode *codes;
    size_t count;
};

static const UniversalCategory categories[] = {
    {"TV",        universalIRTV,        universalIRTVCount       },
    {"Audio",     universalIRAUDIO,     universalIRAUDIOCount    },
    {"Projector", universalIRPROJECTOR, universalIRPROJECTORCount},
    {"AC",        universalIRAC,        universalIRACCount       },
};
static const int NUM_CATEGORIES = sizeof(categories) / sizeof(categories[0]);

// Collects the distinct button names present in a category, in first-seen order.
static std::vector<String> collectButtons(const UniversalCategory &cat) {
    std::vector<String> buttons;
    for (size_t i = 0; i < cat.count; i++) {
        UniversalIRCode entry;
        memcpy_P(&entry, &cat.codes[i], sizeof(UniversalIRCode));
        String name = entry.button;
        bool found = false;
        for (auto &b : buttons) {
            if (b == name) {
                found = true;
                break;
            }
        }
        if (!found) buttons.push_back(name);
    }
    return buttons;
}

// ============================================================================
// THE "SHOOT" SCREEN - cycles every code for one button until SEL confirms
// ============================================================================

static void drawShootScreen(
    const char *categoryLabel, const char *buttonLabel, int index, int total, const char *protocol
) {
    tft.fillScreen(bruceConfig.bgColor);
    drawMainBorder();

    tft.setTextSize(FM);
    tft.setTextColor(bruceConfig.priColor, bruceConfig.bgColor);
    tft.drawCentreString("UNIVERSAL REMOTE", tftWidth / 2, 10, 1);

    tft.setTextSize(FP);
    tft.setTextColor(bruceConfig.secColor, bruceConfig.bgColor);
    tft.drawCentreString(
        String(categoryLabel) + " > " + String(buttonLabel), tftWidth / 2, 30, 1
    );

    tft.setTextSize(FG);
    tft.setTextColor(TFT_WHITE, bruceConfig.bgColor);
    tft.drawCentreString(String(index + 1) + " / " + String(total), tftWidth / 2, tftHeight / 2 - 10, 1);

    tft.setTextSize(FP);
    tft.setTextColor(bruceConfig.priColor, bruceConfig.bgColor);
    tft.drawCentreString(String(protocol), tftWidth / 2, tftHeight / 2 + 20, 1);

    tft.drawCentreString("SEL: it worked! | ESC: stop", tftWidth / 2, tftHeight - 15, 1);
}

static void runUniversalRemote(const UniversalCategory &cat, const String &buttonName) {
    // gather every entry for this button
    std::vector<int> matchIdx;
    for (size_t i = 0; i < cat.count; i++) {
        UniversalIRCode entry;
        memcpy_P(&entry, &cat.codes[i], sizeof(UniversalIRCode));
        if (buttonName == entry.button) matchIdx.push_back(i);
    }
    if (matchIdx.empty()) return;

    int pos = 0;
    bool autoAdvance = true;

    while (1) {
        UniversalIRCode entry;
        memcpy_P(&entry, &cat.codes[matchIdx[pos]], sizeof(UniversalIRCode));

        drawShootScreen(cat.label, buttonName.c_str(), pos, matchIdx.size(), protocolName(entry.protocol));

        sendUniversalIRCode(entry.protocol, entry.address, entry.command);

        // ~250ms window to react/press SEL before auto-advancing to the next brand
        uint32_t t0 = millis();
        bool stop = false;
        bool advance = false;
        while (millis() - t0 < 250) {
            if (check(SelPress)) {
                stop = true;
                break;
            }
            if (check(EscPress)) {
                stop = true;
                advance = false;
                goto EXIT;
            }
            if (check(NextPress)) {
                advance = true;
                break;
            }
            if (check(PrevPress)) {
                pos = (pos - 1 + matchIdx.size()) % matchIdx.size();
                advance = false; // already repositioned, redraw on next loop
                stop = false;
                goto CONT;
            }
            delay(10);
        }

        if (stop) {
            // held here so the user can see what worked; ESC leaves, SEL again repeats it
            drawShootScreen(
                cat.label, buttonName.c_str(), pos, matchIdx.size(), protocolName(entry.protocol)
            );
            tft.setTextSize(FP);
            tft.setTextColor(TFT_GREEN, bruceConfig.bgColor);
            tft.drawCentreString("Matched! SEL: resend | ESC: exit", tftWidth / 2, tftHeight - 30, 1);
            while (1) {
                if (check(EscPress)) goto EXIT;
                if (check(SelPress)) {
                    sendUniversalIRCode(entry.protocol, entry.address, entry.command);
                    delay(150);
                }
                delay(10);
            }
        }

        pos = (pos + 1) % matchIdx.size();
    CONT:;
    }
EXIT:
    return;
}

// ============================================================================
// MENU ENTRY POINT
// ============================================================================

void universalRemoteMenu() {
    int catIndex = 0;
    while (1) {
        options = {};
        for (int i = 0; i < NUM_CATEGORIES; i++) {
            const UniversalCategory *cat = &categories[i];
            options.push_back({cat->label, [=]() {
                                   std::vector<String> buttons = collectButtons(*cat);
                                   int btnIndex = 0;
                                   while (1) {
                                       options = {};
                                       for (auto &b : buttons) {
                                           String bCopy = b;
                                           options.push_back(
                                               {bCopy.c_str(), [=]() { runUniversalRemote(*cat, bCopy); }}
                                           );
                                       }
                                       options.push_back({"Back", []() {}});
                                       int sel = loopOptions(options, MENU_TYPE_REGULAR, cat->label, btnIndex);
                                       if (sel < 0 || sel == (int)buttons.size()) break;
                                       btnIndex = sel;
                                   }
                               }});
        }
        options.push_back({"Back", []() {}});
        int sel = loopOptions(options, MENU_TYPE_REGULAR, "Universal Remote", catIndex);
        if (sel < 0 || sel == NUM_CATEGORIES) break;
        catIndex = sel;
    }
}
