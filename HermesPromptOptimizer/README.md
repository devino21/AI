# Hermes Agent Context Optimizer

Reduce Hermes Agent's fixed startup context while keeping the core agent features intact.

## Quick examples

```bash
# Make the script executable
chmod +x hermes-context-optimize.sh

# Apply all optimizations
./hermes-context-optimize.sh apply

# Verify the patched files and show prompt-size
./hermes-context-optimize.sh verify

# Roll back the most recent optimization
./hermes-context-optimize.sh rollback

# Roll back to a specific backup
./hermes-context-optimize.sh rollback ~/.hermes/context-opt-backups/20260823-153000
```

Running the script with no argument is the same as `apply`:

```bash
./hermes-context-optimize.sh
```

---

## What it does

`hermes-context-optimize.sh` is a standalone Linux script for reducing the always-on prompt/context overhead of Hermes Agent.

It:

- Creates a timestamped backup before making changes.
- Compresses verbose tool-schema descriptions while retaining the tool parameters and handlers.
- Keeps the core Hermes features:
  - browser
  - code execution
  - cron jobs
  - delegation/subagents
  - file tools
  - image generation
  - memory
  - session history/search
  - skills
  - terminal
  - TODOs
  - video
  - vision
  - web
- Removes `tts` and `clarify` from the CLI toolset.
- Sets `agent.execution_guidance: false`.
- Moves a compact execution reminder into `~/.hermes/SOUL.md`.
- Removes the unused built-in `agent.personalities` config block.
- Disables selected low-value skills from the CLI skill index.
- Compile-checks every modified Python file.
- Runs `hermes prompt-size` after applying the changes.
- Supports one-command rollback.

The script **does not change your model, provider, API endpoint, or API credentials**.

---

## Requirements

The defaults assume a normal Hermes installation at:

```text
~/.hermes
~/.hermes/hermes-agent
```

The script requires:

```bash
hermes
patch
bash
```

It also uses the Python environment already installed with Hermes:

```text
~/.hermes/hermes-agent/venv/bin/python
```

This patch set was captured from:

```text
Hermes Agent v0.20.4 (2026.8.18)
```

If the source files differ, the script performs a `patch --dry-run` first and aborts before modifying the Hermes source files.

---

## Install and apply

Put these two files in the same directory:

```text
hermes-context-optimize.sh
README.md
```

Then:

```bash
chmod +x hermes-context-optimize.sh
./hermes-context-optimize.sh apply
```

A backup is created automatically under:

```text
~/.hermes/context-opt-backups/
```

The most recent backup is available through:

```text
~/.hermes/context-opt-backups/latest
```

---

## Verify

Run:

```bash
./hermes-context-optimize.sh verify
```

This will:

1. Check that the required Hermes files exist.
2. Compile-check all patched Python files.
3. Show the Hermes version.
4. Run:

```bash
cd ~/.hermes
HERMES_PLATFORM=cli hermes prompt-size
```

For the authoritative runtime measurement, start a **fresh Hermes session**, send:

```text
hello
```

Then run:

```text
/context all
```

`prompt-size` is useful for comparison, but the live `/context all` result is the better measure of actual startup context.

---

## Roll back

Restore the most recent backup:

```bash
./hermes-context-optimize.sh rollback
```

Restore a specific backup:

```bash
./hermes-context-optimize.sh rollback ~/.hermes/context-opt-backups/20260823-153000
```

Rollback restores:

- `config.yaml`
- `SOUL.md`
- all 11 patched Hermes tool files

The restored Python files are compile-checked automatically.

---

## Tool schemas optimized

The script shortens prompt-facing descriptions in these files:

```text
tools/cronjob_tools.py
tools/session_search_tool.py
tools/terminal_tool.py
tools/file_tools.py
tools/delegate_tool.py
tools/skill_manager_tool.py
tools/browser_use_cli.py
tools/memory_tool.py
tools/code_execution_tool.py
tools/web_tools.py
tools/todo_tool.py
```

The goal is to remove repeated explanation and mini-manuals from the always-on context without removing the underlying tool capability.

---

## CLI tools retained

The resulting CLI toolset is:

```yaml
platform_toolsets:
  cli:
    - browser
    - code_execution
    - cronjob
    - delegation
    - file
    - image_gen
    - memory
    - session_search
    - skills
    - terminal
    - todo
    - video
    - vision
    - web
```

The following are intentionally omitted:

```text
tts
clarify
```

---

## Skills disabled

The script disables these skills for the CLI platform:

```text
airtable
architecture-diagram
ascii-art
ascii-video
baoyu-infographic
box
claude-design
comfyui
design-md
excalidraw
gif-search
heartmula
humanizer
manim-video
notion
openhue
p5js
petdex
polymarket
popular-web-designs
pretext
segment-anything-model
sketch
songsee
songwriting-and-ai-music
svg-illustration
threejs-webgl-scenes
tikz-illustration
touchdesigner-mcp
```

They are **disabled, not deleted**, so the skill files remain installed.

These were intentionally kept enabled:

```text
audiocraft-audio-generation
weights-and-biases
```

---

## Config changes

The script preserves the rest of your existing `config.yaml`, including provider and model configuration.

It sets:

```yaml
agent:
  execution_guidance: false
```

It also removes the unused:

```yaml
agent:
  personalities:
```

block if present.

### Why disable `execution_guidance`?

The built-in execution guidance consumed a significant amount of fixed system-prompt space. The important behavior is retained with a much smaller reminder in `SOUL.md`.

The script adds this section if an `## Execution` section does not already exist:

```markdown
## Execution
Use tools to perform actions rather than merely describing them. Verify important changes before reporting success, read back writes when appropriate, preserve literal IDs/paths exactly, and continue until the requested task is actually complete.
```

If your `SOUL.md` already contains an `## Execution` section, the script leaves it unchanged.

---

## Environment overrides

If Hermes is installed somewhere other than the default locations, set these before running the script:

```bash
export HERMES_HOME=/path/to/.hermes
export HERMES_REPO=/path/to/hermes-agent

./hermes-context-optimize.sh apply
```

Defaults:

```bash
HERMES_HOME="$HOME/.hermes"
HERMES_REPO="$HERMES_HOME/hermes-agent"
```

---

## Expected results

On the system this was developed from, the measured static tool-schema footprint changed from approximately:

```text
52,578 B
```

to:

```text
24,878 B
```

That is roughly a **53% reduction in measured tool-schema size**.

Other measured changes included:

```text
System prompt:
26,379 B -> 20,316 B

Skills index:
9,267 B -> 6,860 B
```

The cron schema also received a large runtime reduction that is not represented correctly by the normal `prompt-size` toolset accounting.

Exact results will vary with:

- Hermes version
- enabled skills
- memory contents
- user profile
- project context files
- platform/tool configuration

---

## Important notes

### Hermes upgrades

Hermes upgrades may replace the patched source files.

After upgrading Hermes:

```bash
./hermes-context-optimize.sh apply
```

If the new Hermes source no longer matches the patch set, the compatibility check will stop instead of blindly patching changed code.

### Do not measure from the Hermes source directory

Run `prompt-size` from `~/.hermes`:

```bash
cd ~/.hermes
HERMES_PLATFORM=cli hermes prompt-size
```

Running it while your current directory is the Hermes source repository can cause repository-level files such as `AGENTS.md` to be counted as project context.

### Behavior tradeoff

The tool implementations and parameters remain intact, but some verbose model-facing guidance is intentionally shortened. After a Hermes upgrade or a fresh deployment, smoke-test the workflows you care about most, especially:

```text
delegation
cron creation
browser automation
web extraction
file editing
terminal execution
session search
```

---

## Command reference

```bash
./hermes-context-optimize.sh apply
```

Apply all context optimizations and create a backup first.

```bash
./hermes-context-optimize.sh verify
```

Compile-check the modified files and show the current prompt-size breakdown.

```bash
./hermes-context-optimize.sh rollback
```

Restore the latest backup.

```bash
./hermes-context-optimize.sh rollback /path/to/backup
```

Restore a specific backup.

```bash
./hermes-context-optimize.sh --help
```

Show the script's built-in usage information.
