import SwiftUI

// The play area in Minecraft's launcher: the same feature as in every other
// game of this tree (KleptonRoomStore.swift, KleptonRoomSpace.swift,
// KleptonBoundary.swift), in the launcher's own look. The owner's rule
// (2026-11-29): "Ich will das immer in jedem Spiel haben".
//
// What is shared and needs nothing here: the rooms (keychain group
// <team>.avpplay.shared, measured once for all games), the room space with its
// card (KLRoomFlow, a scene of KleptonApp for every target), the edge in the
// game (the compositor's encodeBoundary, the same pass for the Mach-O guest),
// the per-game settings (KLRoomGuard: on / room scale / stationary, wall / fade)
// and the default from the installation (KLRoomGuardDefault, KLEPTON_ROOM_GUARD).
//
// What is Minecraft's own: Play goes through the room check (MCBootView.launch),
// and the play area applies to Immersive VR only — in a window there is no edge
// to walk into, so the row stays where it is and greys out (nothing jumps).

/// What the launcher shows about the check before a start; written by
/// MCBootView, read by the launcher's Play row.
@MainActor final class MCRoomGate: ObservableObject {
    static let shared = MCRoomGate()
    /// Play was pressed and there is no play area yet.
    @Published var missing = false
    /// The room space could not be opened, or the check failed.
    @Published var failed = ""

    /// Whether a start in this play mode goes through the play area.
    static func applies(to mode: MCPlayMode) -> Bool { mode.immersive && KLRoomGuard.enabled }
}

/// The launcher's "Play area" row: room scale / stationary / off, wall / fade
/// out at the edge, Measure room and the rest of the settings (RoomSettingsView
/// in a sheet). Always shown; greyed out in windowed play and while a game runs.
struct MCPlayAreaRow: View {
    /// Windowed play, a game running, or the room space open.
    let disabled: Bool
    let windowed: Bool
    let onMeasure: () -> Void

    @AppStorage(KLRoomGuard.modeKey) private var mode = KLRoomGuard.Mode.wall.rawValue
    @AppStorage(KLRoomGuard.styleKey) private var style = KLRoomGuard.Style.roomscale.rawValue
    @AppStorage(KLRoomGuard.enabledKey) private var on = KLRoomGuard.installDefault
    @State private var showSettings = false

    private var kind: String { on ? style : "off" }
    private func setKind(_ v: String) {
        if v == "off" { on = false } else { on = true; style = v }
    }

    var body: some View {
        VStack(alignment: .leading, spacing: 8) {
            MCText(klT("Play area", "Spielbereich"), size: 18, rgb: (255, 255, 160))
            HStack(spacing: 8) {
                kindButton("roomscale", klT("Room scale", "Raumgröße"), klT("walk about", "herumgehen"))
                kindButton("stationary", klT("Stationary", "Stationär"), klT("standing or seated", "stehend, sitzend"))
                kindButton("off", klT("Off", "Aus"), klT("no edge", "kein Rand"))
            }
            HStack(spacing: 8) {
                Text(klT("At the edge", "Am Rand")).font(.caption).foregroundStyle(.white.opacity(0.8))
                    .fixedSize()
                edgeButton(KLRoomGuard.Mode.wall.rawValue, klT("Wall", "Wand"))
                edgeButton(KLRoomGuard.Mode.room.rawValue, klT("Fade out", "Ausblenden"))
            }
            .disabled(!on)
            .opacity(on ? 1 : 0.5)
            HStack(spacing: 8) {
                Button(action: onMeasure) { MCText(klT("Measure room", "Raum vermessen"), size: 16) }
                    .buttonStyle(MCButtonStyle(selected: false, height: 46))
                    .disabled(!on || style != KLRoomGuard.Style.roomscale.rawValue)
                    .accessibilityIdentifier("launcher.room.measure")
                Button { showSettings = true } label: { MCText(klT("More …", "Mehr …"), size: 16) }
                    .buttonStyle(MCButtonStyle(selected: false, height: 46))
                    .accessibilityIdentifier("launcher.room.settings")
            }
            Text(caption)
                .font(.caption).foregroundStyle(.white.opacity(0.7))
                .fixedSize(horizontal: false, vertical: true)
                .accessibilityIdentifier("launcher.room.caption")
        }
        .disabled(disabled)
        .sheet(isPresented: $showSettings) {
            NavigationStack {
                ScrollView { RoomSettingsView(measure: { showSettings = false; onMeasure() }).padding(24) }
                    .navigationTitle(klT("Play area", "Spielbereich"))
                    .toolbar {
                        ToolbarItem(placement: .confirmationAction) {
                            Button(klT("Done", "Fertig")) { showSettings = false }
                        }
                    }
            }
            .frame(minWidth: 640, minHeight: 560)
        }
    }

    private var caption: String {
        if windowed {
            return klT("For Immersive VR only: in a window there is no edge to walk into.",
                       "Nur für Immersive VR: im Fenster gibt es keinen Rand, an den man laufen kann.")
        }
        if !on {
            return klT("Off: no room measuring, no check at the start, nothing near the edge.",
                       "Aus: kein Vermessen, keine Prüfung beim Start, nichts am Rand.")
        }
        if style == KLRoomGuard.Style.stationary.rawValue {
            return klT("A circle 1.5 m across round where you are when the game starts; nothing to measure.",
                       "Ein Kreis von 1,5 m Durchmesser um die Stelle, an der du beim Start bist; ohne Vermessen.")
        }
        return klT("Play starts once the room you are in is recognised or measured — once, for all games.",
                   "Das Spiel startet, sobald dein Raum erkannt oder vermessen ist – einmal, für alle Spiele.")
    }

    private func kindButton(_ tag: String, _ title: String, _ sub: String) -> some View {
        Button { setKind(tag) } label: {
            VStack(spacing: 0) {
                MCText(title, size: 16)
                Text(sub).font(.caption2).foregroundStyle(.white.opacity(0.75))
            }
        }
        .buttonStyle(MCButtonStyle(selected: kind == tag, height: 50))
        .accessibilityIdentifier("launcher.room.kind." + tag)
    }

    private func edgeButton(_ tag: String, _ title: String) -> some View {
        Button { mode = tag } label: { MCText(title, size: 16) }
            .buttonStyle(MCButtonStyle(selected: mode == tag, height: 46))
            .accessibilityIdentifier("launcher.room.edge." + tag)
    }
}

/// Above the Play button: the check before the start, no play area yet, or a
/// failure — the same words as the other games' start windows.
struct MCRoomStatus: View {
    let onSetUp: () -> Void
    let onStationary: () -> Void
    @ObservedObject private var flow = KLRoomFlow.shared
    @ObservedObject private var gate = MCRoomGate.shared

    var body: some View {
        if flow.active && flow.quiet {
            VStack(spacing: 10) {
                HStack(spacing: 10) {
                    ProgressView().tint(.white)
                    Text(klT("Finding the room …", "Raum wird erkannt …")).font(.callout).foregroundStyle(.white)
                }
                HStack(spacing: 14) {
                    Button(klT("Play stationary / seated", "Stationär / sitzend spielen")) { flow.useStationary() }
                    Button(klT("Cancel", "Abbrechen"), role: .cancel) { flow.cancel() }
                }
                .controlSize(.small)
            }
            .accessibilityIdentifier("launcher.room.finding")
        } else if flow.active {
            Label(klT("The room is being measured — follow the card in the room.",
                      "Der Raum wird vermessen – folge der Karte im Raum."),
                  systemImage: "square.dashed")
                .font(.callout).foregroundStyle(.white)
        } else if gate.missing {
            VStack(spacing: 10) {
                Label(klT("There is no play area yet. Set one up first — once, for all games — then the game starts.",
                          "Es gibt noch keinen Spielbereich. Leg zuerst einen an – einmal, für alle Spiele –, dann startet das Spiel."),
                      systemImage: "exclamationmark.triangle.fill")
                    .font(.headline).foregroundStyle(.yellow)
                    .multilineTextAlignment(.center)
                    .fixedSize(horizontal: false, vertical: true)
                HStack(spacing: 14) {
                    Button(klT("Set up the play area", "Spielbereich anlegen"), action: onSetUp)
                        .buttonStyle(.borderedProminent)
                    Button(klT("Play stationary / seated", "Stationär / sitzend spielen"), action: onStationary)
                }
            }
            .accessibilityIdentifier("launcher.room.missing")
        } else if !gate.failed.isEmpty {
            Text(gate.failed).font(.callout).foregroundStyle(.yellow).multilineTextAlignment(.center)
        }
    }
}
