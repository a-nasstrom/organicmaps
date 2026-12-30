import AVFoundation
import Foundation
import os

/// The navigation's spoken instructions in the phone's words (wearable::VoiceNotices), through headphones or
/// the watch's speaker, other audio ducked while speaking. Muted by the user, it says nothing; the last
/// instruction can be heard again.
@MainActor
final class VoiceGuide: NSObject, ObservableObject, AVSpeechSynthesizerDelegate {
  static let enabledKey = "WatchVoice"

  @Published var isEnabled: Bool {
    didSet {
      UserDefaults.standard.set(isEnabled, forKey: Self.enabledKey)
      if !isEnabled {
        synthesizer.stopSpeaking(at: .immediate)
      }
    }
  }

  private let synthesizer = AVSpeechSynthesizer()
  private let logger = Logger(subsystem: "app.organicmaps.watch", category: "voice")
  private var language: String

  init(language: String) {
    self.language = language
    isEnabled = UserDefaults.standard.object(forKey: Self.enabledKey) as? Bool ?? true
    super.init()
    synthesizer.delegate = self
  }

  /// The sound-strings locale for the app's language: its script or region when the phone's voice has one
  /// (zh-Hant, pt-BR, es-MX), else the language; English when there is none.
  nonisolated static func voiceLocale() -> String {
    let preferred = Locale.preferredLanguages.first ?? "en"
    let locale = Locale(identifier: preferred)
    let language = locale.language.languageCode?.identifier ?? "en"
    var candidates = [String]()
    if let script = locale.language.script?.identifier {
      candidates.append("\(language)-\(script)")
    }
    if let region = locale.region?.identifier {
      candidates.append("\(language)-\(region)")
    }
    candidates.append(language)
    return candidates.first {
      Bundle.main.path(forResource: "localize", ofType: "json", inDirectory: "sound-strings/\($0).json") != nil
    } ?? "en"
  }

  func say(_ text: String) {
    guard !text.isEmpty else { return }
    logger.info("Voice (\(self.isEnabled ? "on" : "off", privacy: .public)): \(text, privacy: .public)")
    guard isEnabled else { return }
    speak(text)
  }

  func reset() {
    synthesizer.stopSpeaking(at: .immediate)
  }

  private func speak(_ text: String) {
    let session = AVAudioSession.sharedInstance()
    // Spoken prompts over other audio, as navigation apps do: music ducked, a podcast paused.
    try? session.setCategory(.playback, mode: .voicePrompt, options: [.duckOthers, .interruptSpokenAudioAndMixWithOthers])
    try? session.setActive(true)
    // A newer instruction replaces one still being said.
    synthesizer.stopSpeaking(at: .word)
    let utterance = AVSpeechUtterance(string: text)
    utterance.voice = AVSpeechSynthesisVoice(language: language)
    synthesizer.speak(utterance)
  }

  nonisolated func speechSynthesizer(_: AVSpeechSynthesizer, didFinish _: AVSpeechUtterance) {
    release()
  }

  /// Muted, or the navigation ended, in the middle of an instruction.
  nonisolated func speechSynthesizer(_: AVSpeechSynthesizer, didCancel _: AVSpeechUtterance) {
    release()
  }

  /// Between the instructions no audio session is kept: it costs battery, and other audio stays ducked.
  private nonisolated func release() {
    Task { @MainActor in
      guard !self.synthesizer.isSpeaking else { return }
      try? AVAudioSession.sharedInstance().setActive(false, options: .notifyOthersOnDeactivation)
    }
  }
}
