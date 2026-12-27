import SwiftUI

/// What explains or tells rather than names a row: a hint under a row's title, a notice, a figure's title. In up to two
/// lines of whole words, in a smaller size where they need it. Only a word wider than its place runs (MarqueeText), as
/// the titles of rows do.
struct RowText: View {
  /// The first that fits is shown.
  let texts: [String]
  let font: UIFont
  /// The most lines, by preference.
  let lineLimits: [Int]
  let alignment: TextAlignment
  /// The fonts of the system's styles follow it.
  @Environment(\.dynamicTypeSize) private var dynamicTypeSize

  init(_ texts: [String], font: UIFont, lineLimits: [Int] = [2], alignment: TextAlignment = .leading) {
    self.texts = texts
    self.font = font
    self.lineLimits = lineLimits
    self.alignment = alignment
  }

  init(_ text: String, style: UIFont.TextStyle = .body, maxLines: Int = 2, alignment: TextAlignment = .leading) {
    self.init([text], font: .preferredFont(forTextStyle: style), lineLimits: [maxLines, maxLines + 2],
              alignment: alignment)
  }

  var body: some View {
    ViewThatFits(in: .horizontal) {
      // One flat list: ViewThatFits stops the app on the same id twice, as nested ones give.
      ForEach(candidates, id: \.self) { candidate in
        let scaled = font.withSize(font.pointSize * candidate.scale)
        Text(candidate.text)
          .font(Font(scaled as CTFont))
          // Chosen by the counted lines; one more, should the system break them otherwise, is better than a cut text.
          .lineLimit(candidate.maxLines == 1 ? 1 : nil)
          .multilineTextAlignment(alignment)
          // Lines of whole words: Cyrillic is not hyphenated by the English rules.
          .typesettingLanguage(.init(languageCode: .english))
          .fixedSize(horizontal: false, vertical: true)
          // What it is asked to fit by: the narrowest width of its lines.
          .frame(idealWidth: RowTextFit.width(of: candidate.text, font: scaled, maxLines: candidate.maxLines),
                 maxWidth: .infinity, alignment: alignment == .center ? .center : .leading)
      }
      MarqueeText(text: texts.last ?? "")
        .font(Font(font as CTFont))
    }
    .accessibilityElement(children: .ignore)
    .accessibilityLabel(texts.first ?? "")
  }

  private struct Candidate: Hashable {
    let text: String
    let maxLines: Int
    let scale: CGFloat
  }

  /// In the order they are tried.
  private var candidates: [Candidate] {
    lineLimits.flatMap { maxLines in
      texts.flatMap { text in
        RowTextFit.scales.map { Candidate(text: text, maxLines: maxLines, scale: $0) }
      }
    }
  }
}

/// What a choice in a row means: a sentence.
struct RowHint: View {
  let text: String

  init(_ text: String) {
    self.text = text
  }

  var body: some View {
    RowText(text, style: .caption2, maxLines: 4)
      .foregroundStyle(.secondary)
  }
}

/// The widths that lines of whole words need.
@MainActor
enum RowTextFit {
  /// As FIT_SCALES of Wear OS.
  static let scales: [CGFloat] = [1, 0.95, 0.9, 0.85, 0.8, 0.75]

  private struct Key: Hashable {
    let text: String
    let font: UIFont
    let maxLines: Int
  }

  private static var widths: [Key: CGFloat] = [:]

  /// The narrowest that `text` stands in, in so many lines, no word broken.
  static func width(of text: String, font: UIFont, maxLines: Int) -> CGFloat {
    let key = Key(text: text, font: font, maxLines: maxLines)
    if let width = widths[key] {
      return width
    }
    // A point for the rounding of the glyphs' places.
    let width = narrowest(words(of: text, font: font), maxLines: maxLines).rounded(.up) + 1
    widths[key] = width
    return width
  }

  /// What a line may not break: its width, and with the space after it.
  private struct Word {
    let width: CGFloat
    let advance: CGFloat
  }

  /// By the language's own rules: some write no spaces.
  private static func words(of text: String, font: UIFont) -> [Word] {
    let string = text as NSString, all = CFRange(location: 0, length: string.length)
    let tokenizer = CFStringTokenizerCreate(nil, string, all, kCFStringTokenizerUnitLineBreak, nil)
    func measure(_ part: String) -> CGFloat {
      // Of the line itself: the size of an attributed string leaves out the space after an Arabic word.
      let line = CTLineCreateWithAttributedString(NSAttributedString(string: part, attributes: [.font: font]))
      return CTLineGetTypographicBounds(line, nil, nil, nil)
    }
    var words: [Word] = []
    while CFStringTokenizerAdvanceToNextToken(tokenizer) != [] {
      let range = CFStringTokenizerGetCurrentTokenRange(tokenizer)
      let part = string.substring(with: NSRange(location: range.location, length: range.length))
      words.append(Word(width: measure(part.trimmingCharacters(in: .whitespaces)), advance: measure(part)))
    }
    return words.isEmpty ? [Word(width: measure(text), advance: 0)] : words
  }

  private static func narrowest(_ words: [Word], maxLines: Int) -> CGFloat {
    var low = words.map(\.width).max() ?? 0
    var high = words.reduce(0) { $0 + $1.advance } + 1
    guard lines(of: words, in: low) > maxLines else { return low }
    while high - low > 0.5 {
      let middle = (low + high) / 2
      if lines(of: words, in: middle) > maxLines {
        low = middle
      } else {
        high = middle
      }
    }
    return high
  }

  private static func lines(of words: [Word], in width: CGFloat) -> Int {
    var count = 1, x: CGFloat = 0
    for word in words {
      if x > 0, x + word.width > width {
        count += 1
        x = 0
      }
      x += word.advance
    }
    return count
  }
}
