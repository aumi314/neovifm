import { expect, test } from "bun:test"

import {
  CMDLINE_HISTORY_LIMIT,
  CommandHistory,
  completeCommand,
  parseCommandLine,
} from "../src/cmdline.js"

test("parses cd with a path and empty cd as go-home", () => {
  expect(parseCommandLine(":cd /tmp/My Folder")).toEqual({
    ok: true,
    command: { kind: "change-dir", path: "/tmp/My Folder" },
  })
  expect(parseCommandLine("cd ~/child")).toEqual({
    ok: true,
    command: { kind: "change-dir", path: "~/child" },
  })
  expect(parseCommandLine(":cd")).toEqual({
    ok: true,
    command: { kind: "go-home" },
  })
  expect(parseCommandLine("  :cd   ")).toEqual({
    ok: true,
    command: { kind: "go-home" },
  })
})

test("rejects empty, NUL, newline, and overlong change-dir paths", () => {
  for (const input of [
    ":cd /tmp/bad\0path",
    ":cd /tmp/bad\npath",
    `:cd ${"a".repeat(4097)}`,
  ]) {
    const result = parseCommandLine(input)
    expect(result.ok).toBe(false)
    if (!result.ok) expect(result.error).toContain("path")
  }
})

test("parses mkdir and rename basenames while rejecting invalid names", () => {
  expect(parseCommandLine(":mkdir notes")).toEqual({
    ok: true,
    command: { kind: "mkdir", name: "notes" },
  })
  expect(parseCommandLine(":mkdir spaced name")).toEqual({
    ok: true,
    command: { kind: "mkdir", name: "spaced name" },
  })
  expect(parseCommandLine(":rename renamed.txt")).toEqual({
    ok: true,
    command: { kind: "rename", name: "renamed.txt" },
  })

  for (const input of [
    ":mkdir",
    ":mkdir a/b",
    ":mkdir a\\b",
    ":mkdir .",
    ":mkdir ..",
    `:mkdir ${"a".repeat(256)}`,
    ":rename",
    ":rename a/b",
    ":rename .",
    ":rename ..",
  ]) {
    const result = parseCommandLine(input)
    expect(result.ok).toBe(false)
    if (!result.ok) expect(result.error.length).toBeGreaterThan(0)
  }
})

test("parses sort keys and cycles when no key is given", () => {
  expect(parseCommandLine(":sort")).toEqual({
    ok: true,
    command: { kind: "sort-cycle" },
  })
  expect(parseCommandLine(":sort name")).toEqual({
    ok: true,
    command: { kind: "sort-by", key: "name" },
  })
  expect(parseCommandLine(":sort size")).toEqual({
    ok: true,
    command: { kind: "sort-by", key: "size" },
  })
  expect(parseCommandLine(":sort mtime")).toEqual({
    ok: true,
    command: { kind: "sort-by", key: "mtime" },
  })
  expect(parseCommandLine(":sort ext")).toEqual({
    ok: true,
    command: { kind: "sort-by", key: "extension" },
  })
  expect(parseCommandLine(":sort ctime").ok).toBe(false)
  expect(parseCommandLine(":sort name extra").ok).toBe(false)
})

test("parses tabs, hidden mode, undo, quit, and refresh commands", () => {
  expect(parseCommandLine(":tabnew")).toEqual({
    ok: true,
    command: { kind: "new-tab" },
  })
  expect(parseCommandLine(":tabclose")).toEqual({
    ok: true,
    command: { kind: "close-tab" },
  })
  expect(parseCommandLine(":tabnext")).toEqual({
    ok: true,
    command: { kind: "tab-cycle", delta: 1 },
  })
  expect(parseCommandLine(":tabprev")).toEqual({
    ok: true,
    command: { kind: "tab-cycle", delta: -1 },
  })
  expect(parseCommandLine(":hidden")).toEqual({
    ok: true,
    command: { kind: "toggle-hidden", mode: "show" },
  })
  expect(parseCommandLine(":nohidden")).toEqual({
    ok: true,
    command: { kind: "toggle-hidden", mode: "hide" },
  })
  expect(parseCommandLine(":togglehidden")).toEqual({
    ok: true,
    command: { kind: "toggle-hidden", mode: "toggle" },
  })
  expect(parseCommandLine(":undo")).toEqual({
    ok: true,
    command: { kind: "undo" },
  })
  expect(parseCommandLine(":q")).toEqual({
    ok: true,
    command: { kind: "quit" },
  })
  expect(parseCommandLine(":quit")).toEqual({
    ok: true,
    command: { kind: "quit" },
  })
  expect(parseCommandLine(":refresh")).toEqual({
    ok: true,
    command: { kind: "refresh" },
  })
})

test("parses :help and :h as the built-in help command", () => {
  expect(parseCommandLine(":help")).toEqual({
    ok: true,
    command: { kind: "help" },
  })
  expect(parseCommandLine(":h")).toEqual({
    ok: true,
    command: { kind: "help" },
  })
  expect(parseCommandLine(":help extra").ok).toBe(false)
})

test("reports structured errors for unknown commands and extra arguments", () => {
  const unknown = parseCommandLine(":frobnicate")
  expect(unknown.ok).toBe(false)
  if (!unknown.ok) expect(unknown.error).toContain("frobnicate")

  for (const input of [":tabnew extra", ":hidden extra", ":undo now", ":q now", ":refresh all", ":sort name extra"]) {
    const result = parseCommandLine(input)
    expect(result.ok).toBe(false)
    if (!result.ok) expect(result.error.length).toBeGreaterThan(0)
  }
  expect(parseCommandLine("   ").ok).toBe(false)
  expect(parseCommandLine(":").ok).toBe(false)
})

test("completes command names and cycles through tab commands", () => {
  expect(completeCommand("h", 0)).toBe("help")
  expect(completeCommand("h", 1)).toBe("hidden")
  expect(completeCommand("hel", 0)).toBe("help")
  expect(completeCommand("help", 0)).toBe("help")
  expect(completeCommand("tab", 0)).toBe("tabclose")
  expect(completeCommand("tab", 1)).toBe("tabnew")
  expect(completeCommand("tab", 2)).toBe("tabnext")
  expect(completeCommand("tab", 3)).toBe("tabprev")
  expect(completeCommand("tab", 4)).toBe("tabclose")
  expect(completeCommand("tabc", 0)).toBe("tabclose")
  expect(completeCommand("ref", 0)).toBe("refresh")
  expect(completeCommand("xyz", 0)).toBeUndefined()
  expect(completeCommand("", 0)).toBeUndefined()
  expect(completeCommand("cd /tmp", 0)).toBeUndefined()
})

test("parses filter commands and rejects invalid patterns", () => {
  expect(parseCommandLine(":filter")).toEqual({
    ok: true,
    command: { kind: "set-filter", pattern: "", invert: false },
  })
  expect(parseCommandLine(":filter *.txt")).toEqual({
    ok: true,
    command: { kind: "set-filter", pattern: "*.txt", invert: false },
  })
  expect(parseCommandLine(":filter! node_modules")).toEqual({
    ok: true,
    command: { kind: "set-filter", pattern: "node_modules", invert: true },
  })
  expect(parseCommandLine(":unfilter")).toEqual({
    ok: true,
    command: { kind: "set-filter", pattern: "", invert: false },
  })

  for (const input of [
    ":filter!",
    ":unfilter extra",
    `:filter ${"a".repeat(256)}`,
    ":filter bad\0pattern",
    ":filter bad\npattern",
  ]) {
    const result = parseCommandLine(input)
    expect(result.ok).toBe(false)
    if (!result.ok) expect(result.error.length).toBeGreaterThan(0)
  }
})

test("parses mark, marks, and delmarks commands", () => {
  expect(parseCommandLine(":mark a")).toEqual({
    ok: true,
    command: { kind: "set-mark", mark: "a" },
  })
  expect(parseCommandLine(":delmarks abc")).toEqual({
    ok: true,
    command: { kind: "delete-marks", marks: ["a", "b", "c"] },
  })
  expect(parseCommandLine(":delmarks a c a")).toEqual({
    ok: true,
    command: { kind: "delete-marks", marks: ["a", "c"] },
  })
  expect(parseCommandLine(":marks")).toEqual({
    ok: true,
    command: { kind: "show-marks" },
  })

  for (const input of [
    ":mark",
    ":mark A",
    ":mark ab",
    ":delmarks",
    ":delmarks 1",
    ":delmarks a@",
    ":marks extra",
  ]) {
    const result = parseCommandLine(input)
    expect(result.ok).toBe(false)
    if (!result.ok) expect(result.error.length).toBeGreaterThan(0)
  }
})

test("completes filter and mark commands", () => {
  expect(completeCommand("fil", 0)).toBe("filter")
  expect(completeCommand("filter", 0)).toBe("filter")
  expect(completeCommand("filter", 1)).toBe("filter!")
  expect(completeCommand("unf", 0)).toBe("unfilter")
  expect(completeCommand("mark", 0)).toBe("mark")
  expect(completeCommand("mark", 1)).toBe("marks")
  expect(completeCommand("delm", 0)).toBe("delmarks")
})

test("keeps bounded history and navigates drafts with previous and next", () => {
  const history = new CommandHistory()
  for (let i = 0; i < CMDLINE_HISTORY_LIMIT + 3; i++) {
    history.push(`command-${i}`)
  }
  expect(CMDLINE_HISTORY_LIMIT).toBe(64)
  expect(history.entries).toHaveLength(64)
  expect(history.entries[0]).toBe("command-3")
  expect(history.entries.at(-1)).toBe("command-66")

  expect(history.previous("draft")).toBe("command-66")
  expect(history.previous()).toBe("command-65")
  expect(history.next()).toBe("command-66")
  expect(history.next()).toBe("draft")
  expect(history.next()).toBeUndefined()
})

test("ignores blank history entries and resets navigation on push", () => {
  const history = new CommandHistory()
  history.push("  ")
  history.push("cd child")
  expect(history.entries).toEqual(["cd child"])
  expect(history.previous("draft")).toBe("cd child")
  history.push("refresh")
  expect(history.next()).toBeUndefined()
  expect(history.previous()).toBe("refresh")
})
