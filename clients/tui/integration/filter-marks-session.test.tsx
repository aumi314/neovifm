import { afterEach, expect, test } from "bun:test"
import { mkdir, mkdtemp, realpath, rm, writeFile } from "node:fs/promises"
import { tmpdir } from "node:os"
import { resolve } from "node:path"
import { createSignal } from "solid-js"
import { testRender } from "@opentui/solid"

import { App } from "../src/app.js"
import { startCoreSession } from "../src/core-client.js"
import { initialProbeState, reduceProbeState, type ProbeState } from "../src/probe-state.js"

let root: string | undefined

afterEach(async () => {
  if (root !== undefined) await rm(root, { recursive: true, force: true })
  root = undefined
})

async function waitFor(predicate: () => boolean, timeoutMs = 10_000): Promise<void> {
  const deadline = Date.now() + timeoutMs
  while (!predicate()) {
    if (Date.now() >= deadline) throw new Error("timed out waiting for filter/marks session update")
    await Bun.sleep(10)
  }
}

function normalizedPath(path: string): string {
  return path.replaceAll("\\", "/")
}

test("real session filters filenames and manages named directory marks", async () => {
  const executable = process.env.NEOVIFM_CORE_SESSION
  if (executable === undefined || executable.length === 0) {
    throw new Error("NEOVIFM_CORE_SESSION must point to the built core session")
  }
  root = await realpath(await mkdtemp(resolve(tmpdir(), "neovifm-filter-marks-")))
  const left = resolve(root, "left")
  const right = resolve(root, "right")
  const target = resolve(root, "target")
  const gone = resolve(root, "gone")
  await mkdir(left)
  await mkdir(right)
  await mkdir(target)
  await mkdir(gone)
  await writeFile(resolve(left, "alpha.txt"), "alpha")
  await writeFile(resolve(left, "beta.log"), "beta")
  await writeFile(resolve(left, "Gamma.md"), "gamma")
  await writeFile(resolve(left, ".secret"), "hidden")
  await writeFile(resolve(target, "readme.txt"), "readme")

  const [state, setState] = createSignal<ProbeState>(initialProbeState())
  const errors: Error[] = []
  const session = startCoreSession({
    executable,
    leftPath: left,
    rightPath: right,
    onRecord: (record) => setState((previous) => reduceProbeState(previous, record)),
    onError: (error) => errors.push(error),
  })
  const workspace = () => {
    const current = state()
    return current.phase === "ready" && "workspace" in current ? current.workspace : undefined
  }
  const capabilities = () => {
    const current = state()
    return current.phase === "ready" ? current.hello.capabilities : undefined
  }
  const sessionState = () => {
    const current = state()
    return current.phase === "ready" && "session" in current ? current : undefined
  }
  const commandError = () => sessionState()?.commandError?.message
  const leftPane = () => workspace()?.left
  let setup: Awaited<ReturnType<typeof testRender>> | undefined

  try {
    await waitFor(() => leftPane() !== undefined)
    setup = await testRender(() => <App
      workspace={workspace()}
      capabilities={capabilities()}
      commandError={commandError()}
      onCommand={(command) => session.send(command)}
    />, { width: 140, height: 20 })
    await setup.renderOnce()

    const run = async (line: string) => {
      setup!.mockInput.pressKey(":")
      await setup!.renderOnce()
      expect(setup!.captureCharFrame()).toContain(": COMMAND")
      if (line.length !== 0) await setup!.mockInput.typeText(line)
      setup!.mockInput.pressEnter()
      await setup!.renderOnce()
    }
    const entryNames = () => leftPane()?.entries.map((entry) => entry.name_display) ?? []

    await run("nohidden")
    await waitFor(() => leftPane()?.show_hidden === false)
    expect(entryNames()).toEqual(["Gamma.md", "alpha.txt", "beta.log"])

    await run("filter *.txt")
    await waitFor(() => leftPane()?.filter_pattern === "*.txt")
    expect(entryNames()).toEqual(["alpha.txt"])
    expect(leftPane()?.filter_invert).toBe(false)
    expect(leftPane()?.filter_active).toBe(true)
    expect(leftPane()?.filtered_count).toBe(3)
    await setup.renderOnce()
    expect(setup.captureCharFrame()).toContain("(filter, hidden)")

    setup.mockInput.pressKey("=")
    await setup.renderOnce()
    const filterPrompt = setup.captureCharFrame()
    expect(filterPrompt).toContain(": COMMAND")
    expect(filterPrompt).toContain("filter ")
    await setup.mockInput.typeText("*.md")
    setup.mockInput.pressEnter()
    await waitFor(() => leftPane()?.filter_pattern === "*.md")
    expect(entryNames()).toEqual(["Gamma.md"])

    setup.mockInput.pressKey("z")
    setup.mockInput.pressKey("f")
    await waitFor(() => leftPane()?.filter_pattern === undefined)
    expect(entryNames()).toEqual(["Gamma.md", "alpha.txt", "beta.log"])
    expect(leftPane()?.filter_active).toBe(true)

    await run("hidden")
    await waitFor(() => leftPane()?.show_hidden === true)
    expect(entryNames()).toContain(".secret")

    await run("filter! *.txt")
    await waitFor(() => leftPane()?.filter_invert === true)
    expect(entryNames()).toEqual([".secret", "Gamma.md", "beta.log"])
    expect(leftPane()?.filtered_count).toBe(1)

    await run("unfilter")
    await waitFor(() => leftPane()?.filter_pattern === undefined)
    await waitFor(() => leftPane()?.filter_active === false)
    expect(entryNames()).toEqual([".secret", "Gamma.md", "alpha.txt", "beta.log"])

    await run("mark a")
    await waitFor(() => workspace()?.marks?.some((entry) => entry.mark === "a" && normalizedPath(entry.path_display) === normalizedPath(left)) === true)
    await run("marks")
    expect(setup.captureCharFrame()).toContain("Marks: a ")

    await run(`cd ${target}`)
    await waitFor(() => normalizedPath(leftPane()?.cwd_display ?? "") === normalizedPath(target))
    await run("mark b")
    await waitFor(() => workspace()?.marks?.some((entry) => entry.mark === "b" && normalizedPath(entry.path_display) === normalizedPath(target)) === true)
    await run("marks")
    const markSummary = setup.captureCharFrame()
    expect(markSummary).toContain("Marks: a ")
    expect(markSummary).toContain(" · b ")

    setup.mockInput.pressKey("'")
    setup.mockInput.pressKey("a")
    await waitFor(() => normalizedPath(leftPane()?.cwd_display ?? "") === normalizedPath(left))
    expect(entryNames()).toEqual([".secret", "Gamma.md", "alpha.txt", "beta.log"])

    await run("delmarks a")
    await waitFor(() => workspace()?.marks?.some((entry) => entry.mark === "a") === false)
    const sequenceBeforeMissingMark = sessionState()?.commandSequence ?? -1
    await run("marks")
    expect(setup.captureCharFrame()).toContain("Marks: b ")
    setup.mockInput.pressKey("'")
    setup.mockInput.pressKey("a")
    await waitFor(() => (sessionState()?.commandSequence ?? -1) > sequenceBeforeMissingMark)
    expect(sessionState()?.commandError?.code).toBe("mark-not-set")
    expect(normalizedPath(leftPane()?.cwd_display ?? "")).toBe(normalizedPath(left))

    await run("delmarks b")
    await waitFor(() => (workspace()?.marks?.length ?? 0) === 0)
    await run("marks")
    await setup.renderOnce()
    expect(setup.captureCharFrame()).toContain("No marks")

    await run(`cd ${gone}`)
    await waitFor(() => normalizedPath(leftPane()?.cwd_display ?? "") === normalizedPath(gone))
    await run("mark z")
    await waitFor(() => workspace()?.marks?.some((entry) => entry.mark === "z") === true)
    await run(`cd ${left}`)
    await waitFor(() => normalizedPath(leftPane()?.cwd_display ?? "") === normalizedPath(left))
    await rm(gone, { recursive: true, force: true })
    const beforeMissingSequence = sessionState()?.commandSequence ?? -1
    setup.mockInput.pressKey("'")
    setup.mockInput.pressKey("z")
    await waitFor(() => (sessionState()?.commandSequence ?? -1) > beforeMissingSequence)
    expect(sessionState()?.commandError?.code).toBe("open-directory")
    expect(normalizedPath(leftPane()?.cwd_display ?? "")).toBe(normalizedPath(left))

    expect(errors).toEqual([])
  } finally {
    setup?.renderer.destroy()
    session.close()
    await session.completion
  }
}, { timeout: 60000 })
