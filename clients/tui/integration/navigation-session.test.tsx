import { afterEach, expect, test } from "bun:test"
import { mkdir, mkdtemp, rm, writeFile } from "node:fs/promises"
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

async function waitFor(predicate: () => boolean, timeoutMs = 5_000): Promise<void> {
  const deadline = Date.now() + timeoutMs
  while (!predicate()) {
    if (Date.now() >= deadline) throw new Error("timed out waiting for navigation session update")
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

test("real keyboard navigation toggles hidden files, walks history, and returns home", async () => {
  const executable = process.env.NEOVIFM_CORE_SESSION
  if (executable === undefined || executable.length === 0) {
    throw new Error("NEOVIFM_CORE_SESSION must point to the built core session")
  }
  root = await mkdtemp(resolve(tmpdir(), "neovifm-navigation-"))
  const left = resolve(root, "left")
  const right = resolve(root, "right")
  const home = resolve(root, "home")
  await mkdir(left)
  await mkdir(right)
  await mkdir(home)
  await mkdir(resolve(left, "child"))
  await writeFile(resolve(left, ".secret"), "hidden")
  await writeFile(resolve(left, "visible.txt"), "visible")
  await writeFile(resolve(left, "child", "inside.txt"), "inside")
  await writeFile(resolve(home, "home.txt"), "home")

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
  const leftPane = () => workspace()?.left
  let setup: Awaited<ReturnType<typeof testRender>> | undefined

  try {
    await waitFor(() => workspace() !== undefined)
    setup = await testRender(() => <App
      workspace={workspace()}
      capabilities={capabilities()}
      onCommand={(command) => session.send(command)}
    />, { width: 100, height: 20 })
    await setup.renderOnce()

    setup.mockInput.pressKey("z")
    setup.mockInput.pressKey("a")
    await waitFor(() => leftPane()?.show_hidden === false)
    expect(leftPane()?.entries.map((entry) => entry.name_display)).toEqual(["child", "visible.txt"])
    expect(leftPane()?.filtered_count).toBe(1)
    expect(leftPane()?.filter_active).toBe(true)
    await setup.renderOnce()
    expect(setup.captureCharFrame()).toContain("2 items (hidden)")

    setup.mockInput.pressKey("z")
    setup.mockInput.pressKey("o")
    await waitFor(() => leftPane()?.show_hidden === true)
    expect(leftPane()?.entries.some((entry) => entry.name_display === ".secret")).toBe(true)
    expect(leftPane()?.filtered_count).toBe(0)
    await setup.renderOnce()
    expect(setup.captureCharFrame()).not.toContain("(hidden)")

    setup.mockInput.pressKey("z")
    setup.mockInput.pressKey("m")
    await waitFor(() => leftPane()?.show_hidden === false)

    setup.mockInput.pressKey("l")
    await waitFor(() => normalizedPath(leftPane()?.cwd_display ?? "").endsWith("/child"))
    expect(leftPane()?.show_hidden).toBe(false)

    setup.mockInput.pressKey("H")
    await waitFor(() => normalizedPath(leftPane()?.cwd_display ?? "") === normalizedPath(left))
    expect(leftPane()?.cursor).toBeGreaterThanOrEqual(0)
    expect(leftPane()?.entries[leftPane()!.cursor]?.name_display).toBe("child")
    expect(leftPane()?.show_hidden).toBe(false)

    setup.mockInput.pressKey("L")
    await waitFor(() => normalizedPath(leftPane()?.cwd_display ?? "").endsWith("/child"))
    setup.mockInput.pressKey("o", { ctrl: true })
    await waitFor(() => normalizedPath(leftPane()?.cwd_display ?? "") === normalizedPath(left))
    setup.mockInput.pressKey("L")
    await waitFor(() => normalizedPath(leftPane()?.cwd_display ?? "").endsWith("/child"))

    expect(await session.send({ action: "sort-by", pane: "left", key: "size" })).toBe(true)
    await waitFor(() => leftPane()?.sort_key === "size" && leftPane()?.sort_descending === false)

    setup.mockInput.pressKey("~")
    await waitFor(() => normalizedPath(leftPane()?.cwd_display ?? "") === normalizedPath(home))
    expect(leftPane()?.show_hidden).toBe(false)
    expect(leftPane()?.sort_key).toBe("size")
    expect(leftPane()?.entries.some((entry) => entry.name_display === "home.txt")).toBe(true)

    setup.mockInput.pressKey("H")
    await waitFor(() => normalizedPath(leftPane()?.cwd_display ?? "").endsWith("/child"))
    expect(errors).toEqual([])
  } finally {
    setup?.renderer.destroy()
    restoreEnvironment("HOME", previousHome)
    restoreEnvironment("USERPROFILE", previousProfile)
    session.close()
    await session.completion
  }
}, { timeout: 30000 })
