import { afterEach, expect, test } from "bun:test"
import { mkdir, mkdtemp, realpath, rm, stat, writeFile } from "node:fs/promises"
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
    if (Date.now() >= deadline) throw new Error("timed out waiting for command-line session update")
    await Bun.sleep(10)
  }
}

function normalizedPath(path: string): string {
  return path.replaceAll("\\", "/")
}

function restoreEnvironment(name: string, previous: string | undefined): void {
  if (previous === undefined) delete process.env[name]
  else process.env[name] = previous
}

test("real command line drives navigation, hidden files, sorting, tabs, actions, and errors", async () => {
  const executable = process.env.NEOVIFM_CORE_SESSION
  if (executable === undefined || executable.length === 0) {
    throw new Error("NEOVIFM_CORE_SESSION must point to the built core session")
  }
  root = await realpath(await mkdtemp(resolve(tmpdir(), "neovifm-cmdline-")))
  const left = resolve(root, "left")
  const right = resolve(root, "right")
  const home = resolve(root, "home")
  await mkdir(left)
  await mkdir(right)
  await mkdir(home)
  await mkdir(resolve(left, "child"))
  await mkdir(resolve(left, "other"))
  await mkdir(resolve(left, "with space"))
  await mkdir(resolve(home, "sub"))
  await writeFile(resolve(left, ".secret"), "hidden")
  await writeFile(resolve(left, "visible.txt"), "visible")
  await writeFile(resolve(left, "child", "inside.txt"), "inside")
  await writeFile(resolve(left, "child", "z.txt"), "z")
  await writeFile(resolve(left, "other", "other.txt"), "other")
  await writeFile(resolve(left, "with space", "space.txt"), "space")
  await writeFile(resolve(home, "home.txt"), "home")
  await writeFile(resolve(home, "sub", "home-sub.txt"), "sub")

  const previousHome = process.env.HOME
  const previousProfile = process.env.USERPROFILE
  process.env.HOME = home
  process.env.USERPROFILE = home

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

    await run("cd child")
    await waitFor(() => normalizedPath(leftPane()?.cwd_display ?? "") === normalizedPath(resolve(left, "child")))
    expect(leftPane()?.entries.map((entry) => entry.name_display)).toEqual(["inside.txt", "z.txt"])

    await run(`cd ${resolve(left, "other")}`)
    await waitFor(() => normalizedPath(leftPane()?.cwd_display ?? "") === normalizedPath(resolve(left, "other")))
    expect(leftPane()?.entries.map((entry) => entry.name_display)).toEqual(["other.txt"])

    await run("cd ~")
    await waitFor(() => normalizedPath(leftPane()?.cwd_display ?? "") === normalizedPath(home))
    expect(leftPane()?.entries.map((entry) => entry.name_display)).toEqual(["sub", "home.txt"])

    await run("cd ~/sub")
    await waitFor(() => normalizedPath(leftPane()?.cwd_display ?? "") === normalizedPath(resolve(home, "sub")))
    expect(leftPane()?.entries.map((entry) => entry.name_display)).toEqual(["home-sub.txt"])

    await run(`cd ${left}`)
    await waitFor(() => normalizedPath(leftPane()?.cwd_display ?? "") === normalizedPath(left))

    await run("cd with space")
    await waitFor(() => normalizedPath(leftPane()?.cwd_display ?? "") === normalizedPath(resolve(left, "with space")))
    expect(leftPane()?.entries.map((entry) => entry.name_display)).toEqual(["space.txt"])

    await run(`cd ${left}`)
    await waitFor(() => normalizedPath(leftPane()?.cwd_display ?? "") === normalizedPath(left))

    const beforeError = leftPane()
    await run("cd missing-directory")
    await waitFor(() => sessionState()?.commandError?.code === "open-directory")
    expect(normalizedPath(leftPane()?.cwd_display ?? "")).toBe(normalizedPath(left))
    expect(leftPane()?.snapshot_revision).toBe(beforeError?.snapshot_revision)

    const sendAndWaitForError = async (
      command: Parameters<typeof session.send>[0],
      expectedCode: string,
    ) => {
      const beforeSequence = sessionState()?.commandSequence ?? -1
      const beforeRevision = leftPane()?.snapshot_revision
      expect(await session.send(command)).toBe(true)
      await waitFor(() => (sessionState()?.commandSequence ?? -1) > beforeSequence)
      expect(sessionState()?.commandError?.code).toBe(expectedCode)
      expect(leftPane()?.snapshot_revision).toBe(beforeRevision)
    }
    await sendAndWaitForError({ action: "change-dir", path: "" }, "invalid-path")
    await sendAndWaitForError({ action: "change-dir", path: "a".repeat(4097) }, "invalid-command")
    await sendAndWaitForError({ action: "change-dir", path: "bad\0path" }, "invalid-command")

    expect(await session.send({ action: "change-dir", path: home, pane: "right" })).toBe(true)
    await waitFor(() => normalizedPath(workspace()?.right.cwd_display ?? "") === normalizedPath(home))
    expect(workspace()?.active_pane).toBe("left")

    await run("hidden")
    await waitFor(() => leftPane()?.show_hidden === true)
    await run("nohidden")
    await waitFor(() => leftPane()?.show_hidden === false)
    expect(leftPane()?.entries.some((entry) => entry.name_display === ".secret")).toBe(false)
    expect(leftPane()?.filtered_count).toBe(1)
    await run("togglehidden")
    await waitFor(() => leftPane()?.show_hidden === true)

    await run("nohidden")
    await waitFor(() => leftPane()?.show_hidden === false)
    await run("sort size")
    await waitFor(() => leftPane()?.sort_key === "size")
    await run("sort ext")
    await waitFor(() => leftPane()?.sort_key === "extension")
    await run("sort")
    await waitFor(() => leftPane()?.sort_key !== "extension")

    await run("cd child")
    await waitFor(() => normalizedPath(leftPane()?.cwd_display ?? "") === normalizedPath(resolve(left, "child")))
    expect(leftPane()?.show_hidden).toBe(false)
    expect(leftPane()?.sort_key).not.toBe("extension")

    const firstTabCount = workspace()?.left_tabs?.length ?? 0
    await run("tabnew")
    await waitFor(() => (workspace()?.left_tabs?.length ?? 0) === firstTabCount + 1)
    const secondTabId = workspace()?.left_tabs?.find((tab) => tab.active)?.id
    await run("tabnext")
    await waitFor(() => workspace()?.left_tabs?.find((tab) => tab.active)?.id !== secondTabId)
    await run("tabprev")
    await waitFor(() => workspace()?.left_tabs?.find((tab) => tab.active)?.id === secondTabId)
    await run("tabclose")
    await waitFor(() => (workspace()?.left_tabs?.length ?? 0) === firstTabCount)

    await run(`cd ${resolve(left, "other")}`)
    await waitFor(() => normalizedPath(leftPane()?.cwd_display ?? "") === normalizedPath(resolve(left, "other")))
    await run("mkdir made")
    await waitFor(() => leftPane()?.entries.some((entry) => entry.name_display === "made") === true)
    expect((await stat(resolve(left, "other", "made"))).isDirectory()).toBe(true)
    await run("undo")
    await waitFor(() => leftPane()?.entries.some((entry) => entry.name_display === "made") === false)
    await expect(stat(resolve(left, "other", "made"))).rejects.toMatchObject({ code: "ENOENT" })

    await run(`cd ${resolve(home, "sub")}`)
    await waitFor(() => normalizedPath(leftPane()?.cwd_display ?? "") === normalizedPath(resolve(home, "sub")))
    await run("rename renamed.txt")
    await waitFor(() => leftPane()?.entries.some((entry) => entry.name_display === "renamed.txt") === true)
    expect(await Bun.file(resolve(home, "sub", "renamed.txt")).text()).toBe("sub")

    await writeFile(resolve(home, "sub", "external.txt"), "external")
    await run("refresh")
    await waitFor(() => leftPane()?.entries.some((entry) => entry.name_display === "external.txt") === true)

    const sequenceBeforeUnknown = sessionState()?.commandSequence ?? -1
    await run("frobnicate")
    await setup.renderOnce()
    expect(setup.captureCharFrame()).toContain("Unknown command: frobnicate")
    expect(sessionState()?.commandSequence ?? -1).toBe(sequenceBeforeUnknown)
    expect(errors).toEqual([])
  } finally {
    setup?.renderer.destroy()
    restoreEnvironment("HOME", previousHome)
    restoreEnvironment("USERPROFILE", previousProfile)
    session.close()
    await session.completion
  }
}, { timeout: 60000 })
