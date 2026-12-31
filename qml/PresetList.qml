pragma Singleton
import QtQuick

// What NihilityOS recommends for each graphics card, for the pages that use it.
QtObject {
    // From the documentation of Proton Wineland (docs/UPSCALERS.md), read on 2026-12-31.
    readonly property var cards: ({
        rtx: { PROTON_UPSCALER_UPGRADE: "1" },
        gtx: { PROTON_UPSCALER_UPGRADE: "1" },
        rx9000: { PROTON_UPSCALER_UPGRADE: "1" },
        rx7000: { PROTON_UPSCALER_UPGRADE: "1" },
        rx6000: { PROTON_UPSCALER_UPGRADE: "1", WINE_FSR4_LITE: "1" },
        amd: {},
        arc: { PROTON_UPSCALER_UPGRADE: "1" },
        intel: {}
    })
    readonly property var fast: ({ PROTON_DXVK_LOWLATENCY: "1" })
    readonly property var names: ["PROTON_UPSCALER_UPGRADE", "WINE_FSR4_LITE", "PROTON_DXVK_LOWLATENCY"] // all that a preset can write
    readonly property var limits: ["60", "90", "120", "144"]
    function preset(card, style) { return Object.assign({}, cards[card], style === "fast" ? fast : {}); }

    // For one game: "all" follows the settings of every game, "none" refuses their preset.
    function styleOf(variables) {
        return !names.some(name => name in variables) ? "all" : variables.PROTON_DXVK_LOWLATENCY === "1" ? "fast" : names.some(name => variables[name] === "1") ? "normal" : "none";
    }
    function forGame(card, style, everywhere) {
        const chosen = style === "normal" || style === "fast" ? preset(card, style) : {};
        const all = {};
        // A 0 wins over the settings of every game. The light FSR 4 is automatic on some cards, so its 0 is only written against a 1.
        names.forEach(name => all[name] = style === "all" ? "" : chosen[name] ?? (name !== "WINE_FSR4_LITE" || everywhere[name] === "1" ? "0" : ""));
        return all;
    }
}
