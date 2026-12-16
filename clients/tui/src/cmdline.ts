import type { PaneSortKey } from "./protocol.js"

export const CMDLINE_HISTORY_LIMIT = 64

export const CMDLINE_COMMANDS = [
  "cd",
  "delmarks",
  "filter",
  "filter!",
  "help",
  "hidden",
  "mark",
  "marks",
  "mkdir",
  "nohidden",
  "q",
  "quit",
  "refresh",
  "rename",
  "sort",
  "tabclose",
  "tabnew",
  "tabnext",
  "tabprev",
  "togglehidden",
  "undo",
  "unfilter",
] as const

export type CmdlineSortKey = Extract<PaneSortKey, "name" | "size" | "mtime" | "extension">

export type CmdlineCommand =
  | Readonly<{ kind: "go-home" }>
  | Readonly<{ kind: "change-dir"; path: string }>
  | Readonly<{ kind: "mkdir"; name: string }>
  | Readonly<{ kind: "rename"; name: string }>
  | Readonly<{ kind: "sort-cycle" }>
  | Readonly<{ kind: "sort-by"; key: CmdlineSortKey }>
  | Readonly<{ kind: "new-tab" }>
  | Readonly<{ kind: "close-tab" }>
  | Readonly<{ kind: "tab-cycle"; delta: -1 | 1 }>
  | Readonly<{ kind: "toggle-hidden"; mode: "show" | "hide" | "toggle" }>
  | Readonly<{ kind: "set-filter"; pattern: string; invert: boolean }>
  | Readonly<{ kind: "set-mark"; mark: string }>
  | Readonly<{ kind: "delete-marks"; marks: readonly string[] }>
  | Readonly<{ kind: "show-marks" }>
  | Readonly<{ kind: "undo" }>
  | Readonly<{ kind: "help" }>
  | Readonly<{ kind: "quit" }>
  | Readonly<{ kind: "refresh" }>

export type CmdlineParseResult =
  | Readonly<{ ok: true; command: CmdlineCommand }>
  | Readonly<{ ok: false; error: string }>

const UTF8 = new TextEncoder()

function parseError(error: string): CmdlineParseResult {
  return { ok: false, error }
}

function parsed(command: CmdlineCommand): CmdlineParseResult {
  return { ok: true, command }
}

function noArgumentCommand(name: string, command: CmdlineCommand, argument: string): CmdlineParseResult {
  return argument.length === 0 ? parsed(command) : parseError(`${name} takes no arguments`)
}

function validPath(path: string): boolean {
  return path.length > 0
    && UTF8.encode(path).byteLength <= 4096
    && !path.includes("\0")
    && !path.includes("\n")
    && !path.includes("\r")
}

function validBasename(name: string): boolean {
  return name.length > 0
    && UTF8.encode(name).byteLength <= 255
    && name !== "."
    && name !== ".."
    && !name.includes("/")
    && !name.includes("\\")
    && !name.includes("\0")
    && !name.includes("\n")
    && !name.includes("\r")
}

function validFilterPattern(pattern: string): boolean {
  return pattern.length > 0
    && UTF8.encode(pattern).byteLength <= 255
    && !pattern.includes("\0")
    && !pattern.includes("\n")
    && !pattern.includes("\r")
}

export function parseCommandLine(input: string): CmdlineParseResult {
  const trimmed = input.trim()
  if (trimmed.length === 0) return parseError("Empty command")
  const line = trimmed.startsWith(":") ? trimmed.slice(1).trimStart() : trimmed
  if (line.length === 0) return parseError("Empty command")
  const match = /^(\S+)(?:\s+([\s\S]*))?$/.exec(line)
  if (match === null) return parseError("Invalid command")
  const name = match[1]!
  const argument = (match[2] ?? "").trim()

  switch (name) {
    case "cd":
      if (argument.length === 0) return parsed({ kind: "go-home" })
      return validPath(argument)
        ? parsed({ kind: "change-dir", path: argument })
        : parseError("Invalid path")
    case "filter":
      if (argument.length === 0) return parsed({ kind: "set-filter", pattern: "", invert: false })
      return validFilterPattern(argument)
        ? parsed({ kind: "set-filter", pattern: argument, invert: false })
        : parseError("Invalid filter pattern")
    case "filter!":
      if (argument.length === 0) return parseError("Usage: filter! <pattern>")
      return validFilterPattern(argument)
        ? parsed({ kind: "set-filter", pattern: argument, invert: true })
        : parseError("Invalid filter pattern")
    case "unfilter":
      return noArgumentCommand(name, { kind: "set-filter", pattern: "", invert: false }, argument)
    case "mark":
      if (!/^[a-z]$/.test(argument)) return parseError("Usage: mark <a-z>")
      return parsed({ kind: "set-mark", mark: argument })
    case "delmarks": {
      const letters = argument.replace(/\s+/g, "")
      if (letters.length === 0) return parseError("Usage: delmarks <letters>")
      if (!/^[a-z]+$/.test(letters) || letters.length > 26) {
        return parseError("Marks must be lowercase letters a-z")
      }
      return parsed({ kind: "delete-marks", marks: [...new Set(letters)] })
    }
    case "marks":
      return noArgumentCommand(name, { kind: "show-marks" }, argument)
    case "mkdir":
      if (argument.length === 0) return parseError("Usage: mkdir <name>")
      return validBasename(argument)
        ? parsed({ kind: "mkdir", name: argument })
        : parseError("Invalid directory name")
    case "rename":
      if (argument.length === 0) return parseError("Usage: rename <name>")
      return validBasename(argument)
        ? parsed({ kind: "rename", name: argument })
        : parseError("Invalid name")
    case "sort":
      if (argument.length === 0) return parsed({ kind: "sort-cycle" })
      if (argument === "name") return parsed({ kind: "sort-by", key: "name" })
      if (argument === "size") return parsed({ kind: "sort-by", key: "size" })
      if (argument === "mtime") return parsed({ kind: "sort-by", key: "mtime" })
      if (argument === "ext") return parsed({ kind: "sort-by", key: "extension" })
      return parseError("Sort key must be name, size, mtime, or ext")
    case "tabnew":
      return noArgumentCommand(name, { kind: "new-tab" }, argument)
    case "tabclose":
      return noArgumentCommand(name, { kind: "close-tab" }, argument)
    case "tabnext":
      return noArgumentCommand(name, { kind: "tab-cycle", delta: 1 }, argument)
    case "tabprev":
      return noArgumentCommand(name, { kind: "tab-cycle", delta: -1 }, argument)
    case "hidden":
      return noArgumentCommand(name, { kind: "toggle-hidden", mode: "show" }, argument)
    case "nohidden":
      return noArgumentCommand(name, { kind: "toggle-hidden", mode: "hide" }, argument)
    case "togglehidden":
      return noArgumentCommand(name, { kind: "toggle-hidden", mode: "toggle" }, argument)
    case "undo":
      return noArgumentCommand(name, { kind: "undo" }, argument)
    case "h":
    case "help":
      return noArgumentCommand(name, { kind: "help" }, argument)
    case "q":
    case "quit":
      return noArgumentCommand(name, { kind: "quit" }, argument)
    case "refresh":
      return noArgumentCommand(name, { kind: "refresh" }, argument)
    default:
      return parseError(`Unknown command: ${name}`)
  }
}

export function completeCommand(input: string, cycle = 0): string | undefined {
  const prefix = input.trim()
  if (prefix.length === 0 || /\s/.test(prefix)) return undefined
  const matches = CMDLINE_COMMANDS.filter((command) => command.startsWith(prefix))
  if (matches.length === 0) return undefined
  const index = ((cycle % matches.length) + matches.length) % matches.length
  return matches[index]
}

export class CommandHistory {
  readonly #entries: string[] = []
  #cursor: number | undefined
  #draft = ""

  get entries(): readonly string[] {
    return this.#entries
  }

  push(line: string): void {
    const value = line.trim()
    if (value.length === 0) return
    this.#entries.push(value)
    if (this.#entries.length > CMDLINE_HISTORY_LIMIT) this.#entries.shift()
    this.reset()
  }

  reset(draft = ""): void {
    this.#cursor = undefined
    this.#draft = draft
  }

  previous(current = ""): string | undefined {
    if (this.#entries.length === 0) return undefined
    if (this.#cursor === undefined) {
      this.#draft = current
      this.#cursor = this.#entries.length - 1
    } else if (this.#cursor > 0) {
      this.#cursor -= 1
    }
    return this.#entries[this.#cursor]
  }

  next(): string | undefined {
    if (this.#cursor === undefined) return undefined
    if (this.#cursor + 1 < this.#entries.length) {
      this.#cursor += 1
      return this.#entries[this.#cursor]
    }
    this.#cursor = undefined
    return this.#draft
  }
}
