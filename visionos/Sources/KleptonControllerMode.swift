import Foundation

/// Shared wire values with AVPPlayCore.ControllerMode. Local choices survive app updates.
enum KleptonControllerMode: String, CaseIterable {
    case standard, surreal
    /// A pair of Nintendo Switch Joy-Con, one in each hand. The hands say only WHERE the two
    /// controllers are; every input comes from the Joy-Con, laid out as two Touch controllers
    /// (KleptonControllers.readJoyConLayout), and the game's vibration goes to them. Not a wire
    /// value of AVP Play's: only ever chosen here, in the headset, and offered whether or not
    /// the build has Surreal Touch support.
    case joycon
    static let preferenceKey = "klepton.controllerMode"
    /// Whether this build offers Surreal Touch at all: AVP Play's "Surreal Touch support" off
    /// (KLEPTON_SURREAL_SUPPORT=0) builds it with KLSurrealAvailable NO, and the game then knows only
    /// standard controllers – no controller type to choose, no Surreal panel.
    static let available = surrealAvailable()
    static func surrealAvailable(_ value: String? = Bundle.main.object(forInfoDictionaryKey: "KLSurrealAvailable") as? String) -> Bool {
        value != "NO"
    }
    /// Standard wherever Surreal Touch is not available; a Surreal choice an earlier build stored is
    /// put back then, so the views that read the stored value see the same.
    static func selected(defaults: UserDefaults = .standard,
                         bundleDefault: String? = Bundle.main.object(forInfoDictionaryKey: "KLControllerModeDefault") as? String,
                         available: Bool = Self.available) -> Self {
        guard available else {
            let local = defaults.string(forKey: preferenceKey)
            if local == joycon.rawValue { return .joycon }
            if local == surreal.rawValue { standard.save(defaults: defaults) }
            return .standard
        }
        if let local = defaults.string(forKey: preferenceKey), let mode = Self(rawValue: local) { return mode }
        return bundleDefault.flatMap(Self.init(rawValue:)) ?? .standard
    }
    func save(defaults: UserDefaults = .standard) { defaults.set(rawValue, forKey: Self.preferenceKey) }

    /// The types this build offers, in the picker's order.
    static func choices(available: Bool = Self.available) -> [Self] {
        available ? [.standard, .surreal, .joycon] : [.standard, .joycon]
    }

    /// At Start, before the runtime reads its environment (BootView.boot). Joy-Con:
    ///   * no pinch-to-trigger while a gamepad is connected (KL_GAMEPAD_PINCH=0),
    ///   * no finger joints offered to the game (KL_XR_HAND_TRACKING=0), so its hands follow the
    ///     controller buttons as they do with Touch controllers.
    /// Each only where nothing set it already: a launch line still wins.
    func applyEnvironment() {
        guard self == .joycon else { return }
        setenv("KL_GAMEPAD_PINCH", "0", 0)
        setenv("KL_XR_HAND_TRACKING", "0", 0)
        setenv("KL_GAMEPAD_LAYOUT", "joycon", 0)
    }
}
