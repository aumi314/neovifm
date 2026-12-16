export type HelpSectionId = "navigation" | "selection-views" | "file-operations" | "command-line"

export type HelpLineTone = "section" | "entry"

export interface HelpEntry {
  readonly keys: string
  readonly description: string
}

export interface HelpSection {
  readonly id: HelpSectionId
  readonly title: string
  readonly entries: readonly HelpEntry[]
}

export interface HelpLine {
  readonly text: string
  readonly tone: HelpLineTone
}

export interface HelpFormatOptions {
  readonly width: number
  readonly compact?: boolean
}

export type HelpScrollCommand = "line-up" | "line-down" | "page-up" | "page-down" | "top" | "bottom"

export interface HelpViewport {
  readonly lines: readonly HelpLine[]
  readonly scroll: number
  readonly maxScroll: number
  readonly totalLines: number
  readonly pageHeight: number
}

export const HELP_WIDE_MIN_WIDTH = 88

export const HELP_SECTIONS: readonly HelpSection[] = [
  {
    id: "navigation",
    title: "Navigation",
    entries: [
      { keys: "hjkl / Arrow keys", description: "Move: h parent, j down, k up, l enter or open" },
      { keys: "Backspace / Enter", description: "Parent directory / enter directory or open file" },
      { keys: "gg / G, Home / End", description: "Jump to first / last entry" },
      { keys: "Ctrl+O / H / L", description: "Directory history back / forward" },
      { keys: "~", description: "Go to home directory" },
      { keys: "m<a-z> / '<a-z>", description: "Save current directory to a named mark / jump to saved mark" },
      { keys: "Tab / Ctrl+W w / Ctrl+W p", description: "Switch to the other pane" },
      { keys: "Ctrl+W h / Ctrl+W l", description: "Focus left / right pane" },
      { keys: "/ / ?", description: "Search file names forward / backward" },
      { keys: "n / N", description: "Repeat search forward / backward" },
      { keys: "Ctrl+N / Ctrl+P", description: "Move cursor down / up" },
      { keys: "gl / gh", description: "Enter item / parent directory" },
      { keys: "F10 / ZZ / ZQ", description: "Quit NeoVifm" },
    ],
  },
  {
    id: "selection-views",
    title: "Selection & Views",
    entries: [
      { keys: "t", description: "Toggle selection on current entry" },
      { keys: "v / V", description: "Enter visual-line selection" },
      { keys: "j / k, Down / Up (visual)", description: "Extend / shrink visual-line selection" },
      { keys: "Ctrl+A", description: "Select all visible entries" },
      { keys: "Esc", description: "Clear selection / leave visual mode" },
      { keys: "za / zm / zo", description: "Toggle / hide / show hidden files" },
      { keys: "= / zf", description: "Open filter command line / clear active filename filter" },
      { keys: "Space", description: "Quick-view current entry in the other pane" },
      { keys: "gt / gT", description: "Next / previous tab" },
      { keys: "{count}gt", description: "Activate tab by number, for example 2gt" },
    ],
  },
  {
    id: "file-operations",
    title: "File Operations",
    entries: [
      { keys: "yy / Y", description: "Yank current entry or selection" },
      { keys: "p / P", description: "Put copy / put move into active pane" },
      { keys: "cw / cW", description: "Rename entry / rename root only (repeats for selection)" },
      { keys: "dd / F8", description: "Delete entry to trash (confirm with Enter or Y)" },
      { keys: "F5 / F6 / F7", description: "Copy / move to other pane / create directory" },
      { keys: "u", description: "Undo last file operation" },
      { keys: "F3 / F4", description: "View / edit current entry" },
      { keys: "F9", description: "Mount SSH remote read-only" },
    ],
  },
  {
    id: "command-line",
    title: "Command-Line",
    entries: [
      { keys: ":", description: "Open command line" },
      { keys: ":cd [path]", description: "Change directory; empty path goes home" },
      { keys: ":filter [pattern]", description: "Filter visible names; empty clears" },
      { keys: ":filter! <pattern>", description: "Exclude names matching pattern" },
      { keys: ":unfilter", description: "Clear current filename filter" },
      { keys: ":mark <a-z>", description: "Save current directory as a named mark" },
      { keys: ":marks", description: "Show saved directory marks" },
      { keys: ":delmarks <letters>", description: "Delete one or more named marks" },
      { keys: ":mkdir <name>", description: "Create directory" },
      { keys: ":rename <name>", description: "Rename current entry" },
      { keys: ":sort [name|size|mtime|ext]", description: "Sort active pane; no key cycles sort" },
      { keys: ":tabnew / :tabclose", description: "Open / close tab" },
      { keys: ":tabnext / :tabprev", description: "Next / previous tab" },
      { keys: ":hidden / :nohidden / :togglehidden", description: "Show / hide / toggle hidden files" },
      { keys: ":undo", description: "Undo last file operation" },
      { keys: ":refresh", description: "Refresh both panes" },
      { keys: ":help / :h", description: "Open Help & Keymap" },
      { keys: ":q / :quit", description: "Quit NeoVifm" },
      { keys: "F1", description: "Open or close Help & Keymap" },
      { keys: "Tab / Up / Down (cmdline)", description: "Complete command / browse history" },
      { keys: "Enter / Esc (cmdline)", description: "Run / cancel command" },
    ],
  },
]

function wrapWords(text: string, width: number, firstIndent: string, nextIndent: string): string[] {
  const limit = Math.max(1, Math.floor(width))
  const first = firstIndent.length < limit ? firstIndent : ""
  const next = nextIndent.length < limit ? nextIndent : ""
  const words = text.split(/\s+/).filter((word) => word.length !== 0)
  if (words.length === 0) return [first.trimEnd()]

  const lines: string[] = []
  let indent = first
  let current = ""

  const flush = () => {
    if (current.length === 0) return
    lines.push(`${indent}${current}`)
    current = ""
    indent = next
  }

  for (const word of words) {
    const candidate = current.length === 0 ? word : `${current} ${word}`
    if (indent.length + candidate.length <= limit) {
      current = candidate
      continue
    }
    flush()
    let remaining = word
    while (indent.length + remaining.length > limit) {
      const available = Math.max(1, limit - indent.length)
      lines.push(`${indent}${remaining.slice(0, available)}`)
      remaining = remaining.slice(available)
      indent = next
    }
    current = remaining
  }
  flush()
  return lines.length === 0 ? [first.trimEnd()] : lines
}

function formatSectionLines(sections: readonly HelpSection[], width: number): HelpLine[] {
  const lines: HelpLine[] = []
  sections.forEach((section, sectionIndex) => {
    if (sectionIndex !== 0) lines.push({ text: "", tone: "entry" })
    lines.push({ text: section.title.toUpperCase(), tone: "section" })
    for (const entry of section.entries) {
      for (const text of wrapWords(`${entry.keys} - ${entry.description}`, width, "  ", "    ")) {
        lines.push({ text, tone: "entry" })
      }
    }
  })
  return lines
}

function formatWideLines(sections: readonly HelpSection[], width: number): HelpLine[] {
  const gap = " | "
  const columnWidth = Math.max(12, Math.floor((width - gap.length) / 2))
  const left = formatSectionLines(sections.slice(0, 2), columnWidth)
  const right = formatSectionLines(sections.slice(2), columnWidth)
  const lines: HelpLine[] = []
  for (let index = 0; index < Math.max(left.length, right.length); index++) {
    const leftLine = left[index]
    const rightLine = right[index]
    const leftText = leftLine?.text ?? ""
    const rightText = rightLine?.text ?? ""
    const tone = leftLine?.tone === "section" || rightLine?.tone === "section" ? "section" : "entry"
    if (rightText.length === 0) {
      lines.push({ text: leftText, tone })
    } else {
      lines.push({ text: `${leftText.padEnd(columnWidth)}${gap}${rightText}`, tone })
    }
  }
  return lines
}

export function formatHelpLines(options: HelpFormatOptions): readonly HelpLine[] {
  const width = Math.max(8, Math.floor(options.width))
  const wide = options.compact !== true && width >= HELP_WIDE_MIN_WIDTH
  return wide ? formatWideLines(HELP_SECTIONS, width) : formatSectionLines(HELP_SECTIONS, width)
}

export function sliceHelpLines(lines: readonly HelpLine[], scroll: number, height: number): HelpViewport {
  const pageHeight = Number.isFinite(height) ? Math.max(1, Math.floor(height)) : 1
  const totalLines = lines.length
  const maxScroll = Math.max(0, totalLines - pageHeight)
  const requested = Number.isFinite(scroll) ? Math.floor(scroll) : 0
  const clamped = Math.max(0, Math.min(maxScroll, requested))
  return {
    lines: lines.slice(clamped, clamped + pageHeight),
    scroll: clamped,
    maxScroll,
    totalLines,
    pageHeight,
  }
}

export function scrollHelpLines(
  lines: readonly HelpLine[],
  scroll: number,
  height: number,
  command: HelpScrollCommand,
): number {
  const viewport = sliceHelpLines(lines, scroll, height)
  if (command === "top") return 0
  if (command === "bottom") return viewport.maxScroll
  if (command === "line-up") return Math.max(0, viewport.scroll - 1)
  if (command === "line-down") return Math.min(viewport.maxScroll, viewport.scroll + 1)
  if (command === "page-up") return Math.max(0, viewport.scroll - viewport.pageHeight)
  return Math.min(viewport.maxScroll, viewport.scroll + viewport.pageHeight)
}
