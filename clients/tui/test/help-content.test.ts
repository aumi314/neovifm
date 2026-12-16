import { expect, test } from "bun:test"

import {
  HELP_SECTIONS,
  formatHelpLines,
  scrollHelpLines,
  sliceHelpLines,
} from "../src/help-content.js"

const REQUIRED_TEXT = [
  "hjkl",
  "Arrow keys",
  "gg / G",
  "Ctrl+O / H / L",
  "~",
  "m<a-z> / '<a-z>",
  "Tab / Ctrl+W",
  "Ctrl+W h / Ctrl+W l",
  "/ / ?",
  "n / N",
  "t",
  "v / V",
  "Ctrl+A",
  "Esc",
  "za / zm / zo",
  "= / zf",
  "Space",
  "gt / gT",
  "yy / Y",
  "p / P",
  "cw / cW",
  "dd / F8",
  "F5 / F6 / F7",
  "u",
  "F3 / F4",
  "F9",
  ":cd",
  ":filter [pattern]",
  ":filter! <pattern>",
  ":unfilter",
  ":mark <a-z>",
  ":marks",
  ":delmarks <letters>",
  ":mkdir",
  ":rename",
  ":sort",
  ":tabnew",
  ":tabclose",
  ":tabnext",
  ":tabprev",
  ":hidden",
  ":nohidden",
  ":togglehidden",
  ":undo",
  ":refresh",
  ":help / :h",
  ":q / :quit",
] as const

test("documents the implemented categories and shortcuts", () => {
  expect(HELP_SECTIONS.map((section) => section.title)).toEqual([
    "Navigation",
    "Selection & Views",
    "File Operations",
    "Command-Line",
  ])

  const text = HELP_SECTIONS
    .flatMap((section) => [
      section.title,
      ...section.entries.map((entry) => `${entry.keys} ${entry.description}`),
    ])
    .join("\n")

  for (const required of REQUIRED_TEXT) {
    expect(text).toContain(required)
  }
  expect(text).not.toContain("DD")
  expect(text).not.toContain("q:")
  expect(text).not.toContain("archive")
  expect(text).not.toContain("registers")
})

test("formats compact help lines within width using ASCII only", () => {
  const lines = formatHelpLines({ width: 54, compact: true })
  expect(lines.length).toBeGreaterThan(HELP_SECTIONS.length)
  for (const line of lines) {
    expect(line.text.length).toBeLessThanOrEqual(54)
    expect(/^[\x20-\x7e]*$/.test(line.text)).toBe(true)
  }
  const text = lines.map((line) => line.text).join("\n")
  for (const required of REQUIRED_TEXT) {
    expect(text).toContain(required)
  }
  const navigation = lines.find((line) => line.text.includes("NAVIGATION"))!
  expect(navigation.text).not.toContain("FILE OPERATIONS")
})

test("lays out sections in two columns on wide terminals unless compact is requested", () => {
  const wide = formatHelpLines({ width: 120 })
  const header = wide.find((line) => line.text.includes("NAVIGATION"))!
  expect(header.text).toContain("FILE OPERATIONS")
  expect(header.text).toContain(" | ")
  for (const line of wide) {
    expect(line.text.length).toBeLessThanOrEqual(120)
  }

  const forcedCompact = formatHelpLines({ width: 120, compact: true })
  const compactHeader = forcedCompact.find((line) => line.text.includes("NAVIGATION"))!
  expect(compactHeader.text).not.toContain("FILE OPERATIONS")
})

test("slices wrapped lines into a clamped scroll viewport", () => {
  const lines = formatHelpLines({ width: 60 })
  const viewport = sliceHelpLines(lines, 5, 8)
  expect(viewport.scroll).toBe(5)
  expect(viewport.pageHeight).toBe(8)
  expect(viewport.totalLines).toBe(lines.length)
  expect(viewport.maxScroll).toBe(lines.length - 8)
  expect(viewport.lines).toEqual(lines.slice(5, 13))

  expect(sliceHelpLines(lines, -3, 8).scroll).toBe(0)
  expect(sliceHelpLines(lines, 999, 8).scroll).toBe(lines.length - 8)
  expect(sliceHelpLines(lines, 0, 1).lines).toHaveLength(1)
})

test("scrolls by line, page, top, and bottom while clamping", () => {
  const lines = formatHelpLines({ width: 60 })
  const maxScroll = lines.length - 8

  expect(scrollHelpLines(lines, 4, 8, "line-down")).toBe(5)
  expect(scrollHelpLines(lines, 4, 8, "line-up")).toBe(3)
  expect(scrollHelpLines(lines, 0, 8, "line-up")).toBe(0)
  expect(scrollHelpLines(lines, 4, 8, "page-down")).toBe(12)
  expect(scrollHelpLines(lines, 12, 8, "page-up")).toBe(4)
  expect(scrollHelpLines(lines, maxScroll, 8, "page-down")).toBe(maxScroll)
  expect(scrollHelpLines(lines, 3, 8, "top")).toBe(0)
  expect(scrollHelpLines(lines, 3, 8, "bottom")).toBe(maxScroll)
})
