// The Griffin Jr. user's guide: page design.  The chapters are Markdown (NN-name.md),
// turned into build/ch/NN-name.typ by pandoc with filter.lua; the Makefile appends them to
// this file to make build/guide.typ.
//
// The look is a home-computer manual of the early 1980s: a half-letter page that prints
// two-up as a booklet, black plus one second color, a schoolbook serif for the text and
// a plain sans for headings.

#let spot = rgb("#c2410c")              // the second color (figures/board.py uses it too)
#let paper = rgb("#fbf7ef")
#let screen-blue = rgb("#1100ab")       // the console's background (byte 91 in generated/palette.h)
#let screen-gray = rgb("#111111")       // the same in the 640-wide mode, which has no color
#let serif = ("C059", "Libertinus Serif")
#let sans = ("Nimbus Sans", "DejaVu Sans")
#let mono = ("DejaVu Sans Mono",)

#set document(title: "Griffin Jr. User's Guide")
#set text(font: serif, size: 9.5pt, lang: "en")
#set par(justify: false, leading: 0.62em, spacing: 0.95em)

// ---- boxes and keys (filter.lua turns ::: curious, ::: try, ::: careful and [X]{.key}
// into these) ----------------------------------------------------------------------------

#let labeled-box(label, tint, body) = block(
  width: 100%, breakable: false, above: 1.1em, below: 1.1em,
  inset: (left: 10pt, right: 8pt, top: 7pt, bottom: 8pt),
  stroke: (left: 3pt + spot), fill: tint,
  {
    text(font: sans, size: 7pt, weight: "bold", fill: spot, tracking: 0.08em, upper(label))
    v(-0.45em)
    set text(size: 8.8pt)
    body
  },
)
#let curious(body) = labeled-box("For the curious", paper, body)
#let try(body) = labeled-box("Try this", spot.lighten(88%), body)
#let careful(body) = labeled-box("Careful", luma(235), body)

#let key(body) = box(
  inset: (x: 3pt, y: 0pt), outset: (y: 2.5pt), radius: 2pt, stroke: 0.5pt + luma(90),
  text(font: sans, size: 0.79em, weight: "bold", body),
)

// ---- the index ------------------------------------------------------------------------------
// filter.lua turns {ix="..."} on a heading, []{.ix t="..."} and the first column of the
// reference tables into #ix("term", ...).  A term is "main" or "main!sub"; backticks mark
// code.  make-index() gathers them all with the pages they landed on.

#let ix(..terms) = for t in terms.pos() { [#metadata(t)<ix>] }
#let ix-key(t) = lower(t.replace("`", "").replace("$", "").replace("#", ""))
#let ix-show(t) = for (i, part) in t.split("`").enumerate() {
  if calc.odd(i) { raw(part) } else { part }
}
// (3, 4, 5, 9) -> "3–5, 9"
#let ix-pages(pages) = {
  let runs = ()
  for p in pages.dedup().sorted() {
    if runs.len() > 0 and runs.last().last() + 1 == p { runs.last().push(p) }
    else { runs.push((p,)) }
  }
  runs.map(r => if r.len() > 1 { str(r.first()) + "–" + str(r.last()) } else { str(r.first()) }).join(", ")
}
#let make-index(see: ()) = context {
  // main term -> (pages, subs: sub term -> pages)
  let entries = (:)
  for m in query(<ix>) {
    let page = counter(page).at(m.location()).first()
    let parts = m.value.split("!")
    let e = entries.at(parts.first(), default: (pages: (), subs: (:)))
    if parts.len() == 1 { e.pages.push(page) } else {
      let sub = e.subs.at(parts.at(1), default: ())
      sub.push(page)
      e.subs.insert(parts.at(1), sub)
    }
    entries.insert(parts.first(), e)
  }
  for (from, to) in see {
    entries.insert(from, (pages: (), subs: (:), see: to))
  }
  // A monitor command and a BASIC word can share a spelling (cls and CLS): say which is which.
  let is-code(t) = t.starts-with("`") and t.ends-with("`")
  let keys = entries.keys().filter(is-code).map(ix-key)
  let label(t) = {
    ix-show(t)
    if is-code(t) and keys.filter(k => k == ix-key(t)).len() > 1 {
      if t == upper(t) [ (BASIC)] else [ (monitor)]
    }
  }
  set text(size: 7.6pt)
  set par(leading: 0.45em, spacing: 0.5em, hanging-indent: 1.6em, justify: false)
  show raw: set text(size: 7pt)
  columns(2, gutter: 14pt, {
    let letter = none
    for t in entries.keys().sorted(key: t => (ix-key(t), t)) {
      let e = entries.at(t)
      let first = upper(ix-key(t).first())
      if first.match(regex("[A-Z]")) == none { first = "0–9" }
      if first != letter {
        letter = first
        block(above: 1.1em, below: 0.6em, sticky: true,
          text(font: sans, size: 9pt, weight: "bold", fill: spot, first))
      }
      block(breakable: false, {
        par({
          label(t)
          if "see" in e [, _see_ #ix-show(e.see)]
          else if e.pages.len() > 0 [, #ix-pages(e.pages)]
        })
        for s in e.subs.keys().sorted(key: ix-key) {
          pad(left: 0.8em, par[#ix-show(s), #ix-pages(e.subs.at(s))])
        }
      })
    }
  })
}

// ---- the quick-reference card (19-quick-reference.md) ---------------------------------------
// One leaf, printed on both sides, at the very end where it can be cut out or copied.

#let qr-title(title, sub) = block(width: 100%, fill: spot, inset: (x: 8pt, y: 6pt), radius: 2pt,
  below: 0.9em,
  grid(columns: (1fr, auto), align: horizon,
    text(font: sans, fill: white, weight: "bold", size: 12pt, title),
    text(font: sans, fill: white, size: 7pt, sub)))
// qr-group("Title", [left], [right], [left], [right], ...); w is the width of the left column
#let qr-group(title, w: 38%, ..cells) = block(breakable: false, width: 100%, below: 1.1em, {
  block(below: 2.5pt, text(font: sans, size: 6.6pt, weight: "bold", fill: spot, tracking: 0.07em, upper(title)))
  block(above: 0pt, below: 4pt, line(length: 100%, stroke: 0.4pt + spot))
  grid(columns: (w, 1fr), column-gutter: 5pt, row-gutter: 0.56em, ..cells.pos())
})
#let qr-side(title, sub, body) = {
  set text(size: 6.9pt)
  set par(leading: 0.4em, spacing: 0.5em, justify: false)
  show raw: set text(size: 6.5pt)
  qr-title(title, sub)
  columns(2, gutter: 12pt, body)
}

// ---- listings -----------------------------------------------------------------------------

#show raw: set text(font: mono, size: 8pt)
#show raw.where(block: false): it => text(fill: rgb("#7c2d12"), it)

// What the screen shows: white on the console's blue, 53 columns wide.
#show raw.where(block: true, lang: "screen"): it => block(
  fill: screen-blue, inset: (x: 7pt, y: 7pt), radius: 3pt, breakable: false,
  above: 1em, below: 1em,
  text(fill: white, size: 7.6pt, it),
)
// The 80-column screen of `mode 640`: white on near-black, small enough for 80 columns.
#show raw.where(block: true, lang: "screen80"): it => block(
  fill: screen-gray, inset: (x: 7pt, y: 7pt), radius: 3pt, breakable: false,
  above: 1em, below: 1em,
  text(fill: white, size: 5.9pt, it),
)
// Anything else in a block is something to type, or a file's contents.
#show raw.where(block: true): it => {
  if it.lang == "screen" or it.lang == "screen80" { it } else {
    block(width: 100%, inset: (left: 9pt, y: 5pt), stroke: (left: 1.5pt + luma(150)), it)
  }
}

// ---- tables and figures ---------------------------------------------------------------------

#set table(stroke: none, inset: (x: 5pt, y: 3.5pt), align: left + top)
#show table: set text(size: 8.5pt)
#show table: set par(justify: false, leading: 0.5em)
#let th(body) = text(font: sans, size: 7.5pt, weight: "bold", fill: spot, body)   // a column heading
#show figure.where(kind: table): set block(breakable: true)
#show figure.where(kind: table): set align(left)
#set figure(gap: 0.7em)
#show figure.caption: set text(font: sans, size: 7.5pt)
#set figure.caption(separator: [. ])
#show figure.where(kind: image): set figure(supplement: [Figure])
#let horizontalrule = line(length: 100%, stroke: 0.5pt + luma(150))
#show link: set text(fill: spot)
#set list(marker: box(width: 4pt, height: 4pt, fill: spot, baseline: -1.5pt), indent: 0.4em)
#set enum(indent: 0.4em)
#set terms(hanging-indent: 1.2em)

// ---- headings ---------------------------------------------------------------------------------

#set heading(numbering: (..n) => if n.pos().len() == 1 { numbering("1", ..n) })
// The first appendix calls #appendices(): chapters are then lettered and called APPENDIX.
#let chapter-word = state("chapter-word", "CHAPTER")
#let appendix-numbering = (..n) => if n.pos().len() == 1 { numbering("A", ..n) }
#let appendices() = {
  counter(heading).update(0)
  chapter-word.update("APPENDIX")
}
#show heading: set text(font: sans)
#show heading.where(level: 1): it => {
  pagebreak(weak: true)
  v(0.3in)
  if it.numbering != none {
    grid(columns: (auto, 1fr), column-gutter: 8pt, align: bottom,
      text(size: 44pt, weight: "bold", fill: spot, counter(heading).display(it.numbering)),
      pad(bottom: 5pt, text(size: 8pt, weight: "bold", tracking: 0.15em, fill: spot,
        context chapter-word.get())))
    v(0.1em)
  }
  text(size: 21pt, weight: "bold", it.body)
  v(0.2em)
  line(length: 100%, stroke: 1.5pt + spot)
  v(0.6em)
}
#show heading.where(level: 2): it => block(above: 1.6em, below: 0.8em,
  text(size: 12.5pt, weight: "bold", it.body))
#show heading.where(level: 3): it => block(above: 1.4em, below: 0.85em,
  text(size: 9.5pt, weight: "bold", fill: spot, it.body))

// ---- title page ---------------------------------------------------------------------------------

// Margins for double-sided printing and a comb binding: the holes take the first 3/8 in
// of the inside edge, so the inside margin is the wide one.
#set page(width: 5.5in, height: 8.5in,
  margin: (inside: 0.8in, outside: 0.45in, top: 0.7in, bottom: 0.75in))

#page(fill: spot, margin: (inside: 0.8in, outside: 0.45in, y: 0.6in))[
  #set text(font: sans, fill: white)
  #v(1.3in)
  #text(size: 46pt, weight: "bold")[Griffin Jr.]
  #v(-1.6em)
  #line(length: 100%, stroke: 2pt + white)
  #v(-0.3em)
  #text(size: 17pt)[User's Guide]
  #v(1fr)
  #block(fill: screen-blue, inset: 12pt, radius: 4pt, width: 100%,
    text(font: mono, size: 9pt)[C:/> hello #box(fill: white, width: 0.6em, height: 0.95em, baseline: 0.15em)])
  #v(0.5in)
  #text(size: 9pt)[A 68000 computer with color pictures, sound, a joystick port and nothing hidden.]
]

#page[
  #v(1fr)
  #set text(size: 8pt)
  This guide describes the Griffin Jr. board revision 2 and the firmware and programs
  built from the same source tree. Every command, listing and screen picture in it was
  produced by running the machine's own software in the emulator, because the revision 2
  board has not yet been built. The colors in the pictures are those the emulator works
  out for an ideal television.

  The drawing of the board in chapter 1, and the positions and pins of the sockets given
  in chapters 1 and 10, are those of the earlier board, revision C3.

  The Griffin Jr. was designed in October 2026.
]

// ---- contents, then the chapters ----------------------------------------------------------------

#set page(
  numbering: "1",
  header: context {
    let here-page = here().page()
    let starts = query(heading.where(level: 1)).filter(h => h.location().page() == here-page)
    if starts.len() == 0 {
      let before = query(heading.where(level: 1).before(here()))
      if before.len() > 0 {
        set text(font: sans, size: 7.5pt, fill: luma(90))
        grid(columns: (1fr, auto), [Griffin Jr. User's Guide], before.last().body)
        v(-0.6em)
        line(length: 100%, stroke: 0.4pt + luma(150))
      }
    }
  },
  footer: context align(center, text(font: sans, size: 8pt, counter(page).display("1"))),
)
#counter(page).update(1)

#{
  show heading: none
  heading(numbering: none, outlined: false)[Contents]
}
#v(0.3in)
#text(font: sans, size: 21pt, weight: "bold")[Contents]
#v(0.2em)
#line(length: 100%, stroke: 1.5pt + spot)
#v(0.6em)
#{
  show outline.entry.where(level: 1): it => {
    v(0.5em)
    text(font: sans, weight: "bold", it)
  }
  outline(title: none, depth: 2, indent: 1.4em)
}

// The chapters follow (the Makefile appends them).
