#!/usr/bin/env bash
set -Eeuo pipefail

# Hermes Agent context optimization - standalone Linux installer
# Tested against Hermes Agent v0.20.4 (2026.8.18).
# Applies only the prompt/context changes documented in the companion guide.

HERMES_HOME="${HERMES_HOME:-$HOME/.hermes}"
HERMES_REPO="${HERMES_REPO:-$HERMES_HOME/hermes-agent}"
PYTHON="$HERMES_REPO/venv/bin/python"
BACKUP_ROOT="$HERMES_HOME/context-opt-backups"

TOOL_FILES=(
  cronjob_tools.py
  session_search_tool.py
  terminal_tool.py
  file_tools.py
  delegate_tool.py
  skill_manager_tool.py
  browser_use_cli.py
  memory_tool.py
  code_execution_tool.py
  web_tools.py
  todo_tool.py
)

DISABLED_SKILLS=(
  airtable architecture-diagram ascii-art ascii-video baoyu-infographic box
  claude-design comfyui design-md excalidraw gif-search heartmula humanizer
  manim-video notion openhue p5js petdex polymarket popular-web-designs pretext
  segment-anything-model sketch songsee songwriting-and-ai-music svg-illustration
  threejs-webgl-scenes tikz-illustration touchdesigner-mcp
)

log() { printf '\n==> %s\n' "$*"; }
die() { printf '\nERROR: %s\n' "$*" >&2; exit 1; }

preflight() {
  [[ -d "$HERMES_REPO/tools" ]] || die "Hermes repo not found: $HERMES_REPO"
  [[ -x "$PYTHON" ]] || die "Hermes Python not found: $PYTHON"
  command -v patch >/dev/null || die "'patch' is required (install your distro's patch package)."
  command -v hermes >/dev/null || die "'hermes' is not in PATH."
  for f in "${TOOL_FILES[@]}"; do
    [[ -f "$HERMES_REPO/tools/$f" ]] || die "Missing $HERMES_REPO/tools/$f"
  done
}

backup_files() {
  local ts dir
  ts=$(date +%Y%m%d-%H%M%S)
  dir="$BACKUP_ROOT/$ts"
  mkdir -p "$dir/tools"

  cp "$HERMES_HOME/config.yaml" "$dir/config.yaml"
  if [[ -f "$HERMES_HOME/SOUL.md" ]]; then
    cp "$HERMES_HOME/SOUL.md" "$dir/SOUL.md"
  else
    : > "$dir/SOUL.was-absent"
  fi

  for f in "${TOOL_FILES[@]}"; do
    cp "$HERMES_REPO/tools/$f" "$dir/tools/$f"
  done

  ln -sfn "$dir" "$BACKUP_ROOT/latest"
  printf '%s
' "$dir"
}

source_patch_state() {
  local hits=0
  grep -q 'Create and manage scheduled jobs' "$HERMES_REPO/tools/cronjob_tools.py" && ((hits+=1)) || true
  grep -q 'Search or read Hermes conversation history' "$HERMES_REPO/tools/session_search_tool.py" && ((hits+=1)) || true
  grep -q 'Execute shell commands in a persistent Linux environment' "$HERMES_REPO/tools/terminal_tool.py" && ((hits+=1)) || true
  grep -q 'Read text files with line numbers and pagination' "$HERMES_REPO/tools/file_tools.py" && ((hits+=1)) || true
  grep -q 'Spawn isolated subagents' "$HERMES_REPO/tools/delegate_tool.py" && ((hits+=1)) || true
  grep -q 'Create, patch, edit, delete, or manage files within Hermes skills' "$HERMES_REPO/tools/skill_manager_tool.py" && ((hits+=1)) || true
  grep -q 'Drive a real browser by executing Python with pre-imported browser helpers' "$HERMES_REPO/tools/browser_use_cli.py" && ((hits+=1)) || true
  grep -q 'Save compact, durable facts across sessions' "$HERMES_REPO/tools/memory_tool.py" && ((hits+=1)) || true
  grep -q 'Run Python that calls Hermes tools programmatically' "$HERMES_REPO/tools/code_execution_tool.py" && ((hits+=1)) || true
  grep -q 'Search the web and return titles, URLs, and snippets' "$HERMES_REPO/tools/web_tools.py" && ((hits+=1)) || true
  grep -q 'Manage the current session task list' "$HERMES_REPO/tools/todo_tool.py" && ((hits+=1)) || true

  if [[ $hits -eq 11 ]]; then
    echo patched
  elif [[ $hits -eq 0 ]]; then
    echo unpatched
  else
    echo mixed
  fi
}

apply_tool_patches() {
  local state patchfile
  state=$(source_patch_state)
  case "$state" in
    patched)
      log "Tool schemas already appear optimized; skipping source patch"
      return 0
      ;;
    mixed)
      die "Tool files are in a mixed patch state. Restore a clean Hermes install or use rollback first."
      ;;
  esac

  patchfile=$(mktemp)
  cat > "$patchfile" <<'HERMES_TOOL_PATCH'
--- a/tools/cronjob_tools.py
+++ b/tools/cronjob_tools.py
@@ -1623,136 +1623,94 @@
 
 CRONJOB_SCHEMA = {
     "name": "cronjob",
-    "description": """Manage scheduled cron jobs with a single compressed tool.
-
-Use action='create' to schedule a new job from a prompt or one or more skills.
-Use action='list' to inspect jobs.
-Use action='update', 'pause', 'resume', 'remove', or 'run' to manage an existing job.
-
-action='run' fires the job immediately in the BACKGROUND (like delegate_task): the call returns at once with a handle and the job's outcome re-enters the conversation as a new message when it finishes. Do not wait or poll after triggering a run — just continue. Optionally pass 'prompt' with action='run' to inject transient per-run context (appended to the job's stored prompt for that single fire only, never persisted).
-
-To stop a job the user no longer wants: first action='list' to find the job_id, then action='remove' with that job_id. Never guess job IDs — always list first.
-
-Jobs run in a fresh session with no current-chat context, so prompts must be self-contained.
-If skills are provided on create, the future cron run loads those skills in order, then follows the prompt as the task instruction.
-On update, passing skills=[] clears attached skills.
-
-NOTE: The agent's final response is auto-delivered to the target. Put the primary
-user-facing content in the final response. Cron jobs run autonomously with no user
-present — they cannot ask questions or request clarification.
-
-Scheduling from cron-run sessions is disabled by default and enabled via cron.allow_agent_scheduling in config.yaml. When enabled, jobs created from a cron run are user-owned in the same flat job table as every other job, and their delivery resolves to the creating job's own persistent target — never to the ephemeral cron-run session. Prefer updating an existing job (list first, then update by job_id) over creating near-duplicates.""",
+    "description": (
+        "Create and manage scheduled jobs. "
+        "Actions: create, list, update, pause, resume, remove, run. "
+        "Create requires schedule and prompt. Existing-job actions require job_id. "
+        "List before modifying a job; never guess IDs. "
+        "Jobs run in fresh sessions, so prompts must be self-contained. "
+        "run executes immediately in the background."
+    ),
     "parameters": {
         "type": "object",
         "properties": {
             "action": {
                 "type": "string",
-                "description": "One of: create, list, update, pause, resume, remove, run. When action=create, the 'schedule' and 'prompt' fields are REQUIRED."
+                "description": "create, list, update, pause, resume, remove, or run."
             },
             "job_id": {
                 "type": "string",
-                "description": "Required for update/pause/resume/remove/run"
+                "description": "Job ID for update/pause/resume/remove/run."
             },
             "prompt": {
                 "type": "string",
-                "description": "For create: the full self-contained prompt. If skills are also provided, this becomes the task instruction paired with those skills. For run: optional transient context appended to the stored prompt for that single fire only (never persisted)."
+                "description": "Self-contained job prompt; with run, optional one-time extra context."
             },
             "schedule": {
                 "type": "string",
-                "description": "REQUIRED for action=create. For create/update: '30m', 'every 2h', '0 9 * * *', or ISO timestamp. Examples: '30m' (every 30 minutes), 'every 2h' (every 2 hours), '0 9 * * *' (daily at 9am), '2026-06-01T09:00:00' (one-shot). You MUST include this field when action=create."
+                "description": "Schedule: e.g. '30m', 'every 2h', '0 9 * * *', or ISO timestamp. Required for create."
             },
             "name": {
                 "type": "string",
-                "description": "Optional human-friendly name"
+                "description": "Optional job name."
             },
             "repeat": {
                 "type": "integer",
-                "description": "Optional repeat count. Omit for defaults (once for one-shot, forever for recurring)."
+                "description": "Optional repeat count."
             },
             "deliver": {
                 "type": "string",
-                "description": "Omit this parameter to auto-deliver back to the current chat and topic (recommended). Auto-detection preserves thread/topic context. Only set explicitly when the user asks to deliver somewhere OTHER than the current conversation. Values: 'origin' (same as omitting), 'local' (no delivery, save only), 'all' (fan out to every connected home channel), or platform:chat_id:thread_id for a specific destination. Combine with comma: 'origin,all' delivers to the origin plus every other connected channel. Examples: 'telegram:-1001234567890:17585', 'discord:#engineering', 'sms:+15551234567', 'all'. WARNING: 'platform:chat_id' without :thread_id loses topic targeting. 'all' resolves at fire time, so a job created before a channel was wired up will pick it up automatically once connected."
+                "description": "Delivery target. Omit for current chat/topic. Values include origin, local, all, or platform:chat_id:thread_id."
             },
             "skills": {
                 "type": "array",
                 "items": {"type": "string"},
-                "description": "Optional ordered list of skill names to load before executing the cron prompt. On update, pass an empty array to clear attached skills."
+                "description": "Ordered skills to load. [] on update clears them."
             },
             "script": {
                 "type": "string",
-                "description": f"Optional path to a script that runs each tick. In the default mode its stdout is injected into the agent's prompt as context (data-collection / change-detection pattern). With no_agent=True, the script IS the job and its stdout is delivered verbatim (classic watchdog pattern). Relative paths resolve under {display_hermes_home()}/scripts/. ``.sh``/``.bash`` extensions run via bash, everything else via Python. On update, pass empty string to clear."
+                "description": "Optional script run each tick; stdout becomes agent context. With no_agent=true, stdout is delivered directly. Empty string clears."
             },
             "monitor_script": {
                 "type": "string",
-                "description": f"Optional monitor-mode source script (same rules as `script`: relative to {display_hermes_home()}/scripts/, .sh/.bash via bash, else Python). Each tick it runs FIRST and its output is hashed as exact bytes: UNCHANGED output suppresses the agent run entirely (no LLM, no delivery, recorded as a silent no_change tick); CHANGED output injects a MONITOR CHANGE DETECTED block (unified diff + new output) into the prompt before a normal agent run. The first tick always runs the agent (baseline). Scripts must emit STABLE output — no timestamps or random ordering — or every tick looks changed. Mutually exclusive with monitor_url; incompatible with no_agent=True. On update, pass empty string to clear."
+                "description": "Optional change-monitor script. Unchanged output skips the agent; changed output triggers it. Mutually exclusive with monitor_url and no_agent."
             },
             "monitor_url": {
                 "type": "string",
-                "description": "Optional http(s) URL used as the monitor source instead of a script — fetched with a bounded GET (30s timeout, 256KB cap) each tick. Same hash-suppression semantics as monitor_script. Mutually exclusive with monitor_script. On update, pass empty string to clear."
+                "description": "Optional URL change monitor. Mutually exclusive with monitor_script."
             },
             "no_agent": {
                 "type": "boolean",
                 "default": False,
-                "description": (
-                    "Default: False (LLM-driven job — the agent runs the prompt each tick). "
-                    "Set True to skip the LLM entirely: the scheduler just runs ``script`` on schedule and delivers its stdout verbatim. No tokens, no agent loop, no model override honoured. "
-                    "\n\n"
-                    "REQUIREMENTS when True: ``script`` MUST be set (``prompt`` and ``skills`` are ignored). "
-                    "\n\n"
-                    "DELIVERY SEMANTICS when True: "
-                    "(a) non-empty stdout is sent verbatim as the message; "
-                    "(b) EMPTY stdout means SILENT — nothing is sent to the user and they won't see anything happened, so design your script to stay quiet when there's nothing to report (the watchdog pattern); "
-                    "(c) non-zero exit / timeout sends an error alert so a broken watchdog can't fail silently. "
-                    "\n\n"
-                    "WHEN TO USE True: recurring script-only pings where the script itself produces the exact message text (memory/disk/GPU watchdogs, threshold alerts, heartbeats, CI notifications, API pollers with a fixed output shape). "
-                    "WHEN TO USE False (default): anything that needs reasoning — summarize a feed, draft a daily briefing, pick interesting items, rephrase data for a human, follow conditional logic based on content."
-                ),
+                "description": "If true, run script without an LLM and deliver stdout directly. Requires script."
             },
             "context_from": {
                 "type": "array",
                 "items": {"type": "string"},
-                "description": (
-                    "Optional job ID or list of job IDs whose most recent completed output is "
-                    "injected into the prompt as context before each run. "
-                    "Use this to chain cron jobs: job A collects data, job B processes it. "
-                    "Each entry must be a valid job ID (from cronjob action='list'); "
-                    "for a job's OWN previous output, prefer the `continuity` flag. "
-                    "Note: injects the most recent completed output — does not wait for "
-                    "upstream jobs running in the same tick. "
-                    "On update, pass an empty array to clear."
-                ),
+                "description": "Job IDs whose latest completed output is injected as context. [] clears."
             },
             "continuity": {
                 "type": "boolean",
-                "description": (
-                    "When true, this recurring job carries continuity across runs: each run "
-                    "wakes up with the job's own most recent output injected into its prompt, "
-                    "so it can dedupe against what was already reported and continue where the "
-                    "last run left off (scouts, monitors, incremental digests). "
-                    "First run has no previous output and runs unchanged. "
-                    "On update, pass false to turn continuity off (other context_from entries "
-                    "are preserved). Default: false."
-                ),
+                "description": "Inject this job's previous output into its next run."
             },
             "enabled_toolsets": {
                 "type": "array",
                 "items": {"type": "string"},
-                "description": "Optional list of toolset names to restrict the job's agent to (e.g. [\"web\", \"terminal\", \"file\", \"delegation\"]). When set, only tools from these toolsets are loaded, significantly reducing input token overhead. When omitted, all default tools are loaded. Infer from the job's prompt — e.g. use \"web\" if it calls web_search, \"terminal\" if it runs scripts, \"file\" if it reads files, \"delegation\" if it calls delegate_task. On update, pass an empty array to clear."
+                "description": "Restrict the job agent to these toolsets. [] clears; omit for defaults."
             },
             "workdir": {
                 "type": "string",
-                "description": "Optional absolute path to run the job from. When set, AGENTS.md / CLAUDE.md / .cursorrules from that directory are injected into the system prompt, and the terminal/file/code_exec tools use it as their working directory — useful for running a job inside a specific project repo. Must be an absolute path that exists. When unset (default), preserves the original behaviour: no project context files, tools use the scheduler's cwd. On update, pass an empty string to clear. Jobs with workdir run sequentially (not parallel) to keep per-job directories isolated."
+                "description": "Optional absolute working directory and project-context source. Empty string clears."
             },
             "attach_to_session": {
                 "type": "boolean",
-                "description": "When True, this job becomes CONTINUABLE: the user can reply to its delivery and the agent has the brief in context instead of asking 'what is that?'. On thread-capable platforms (Telegram topics, Discord/Slack threads) a dedicated thread is opened for the job and its replies; on DM-only platforms (WhatsApp/Signal) the brief is mirrored into the origin DM session. Use this for conversational recurring jobs the user will reply to — daily briefings, reminders that kick off follow-up work. Leave unset for fire-and-forget alerts/watchdogs. Overrides the global cron.mirror_delivery config for this one job. Only the origin chat is touched (never fan-out targets); no effect when deliver='local'."
+                "description": "Make deliveries continuable so user replies retain the job context."
             },
         },
         "required": ["action"]
     }
 }
 
-
 def check_cronjob_requirements() -> bool:
     """
     Check if cronjob tools can be used.
--- a/tools/session_search_tool.py
+++ b/tools/session_search_tool.py
@@ -1128,167 +1128,56 @@
 SESSION_SEARCH_SCHEMA = {
     "name": "session_search",
     "description": (
-        "Search past sessions stored in the local session DB, or scroll inside one. "
-        "FTS5-backed retrieval over the SQLite message store. No LLM calls — every "
-        "shape returns actual messages from the DB.\n\n"
-        "SOURCE-FIRST LIMIT\n\n"
-        "  This tool searches Hermes conversation history only. It is not evidence "
-        "about the current contents of external sources. If the user provided a "
-        "direct source such as a URL, phone number/contact, app/thread, file path, "
-        "account, website, or live system, inspect that original source before or "
-        "instead of session_search when accessible. Use session_search as secondary "
-        "context for what was previously said, not as primary proof of what the "
-        "source currently contains. If the original source is inaccessible, say so "
-        "and why before falling back to session history. Do not conclude 'not found' "
-        "or 'no prior correspondence' from session_search alone when a direct source "
-        "was provided.\n\n"
-        "FOUR CALLING SHAPES\n\n"
-        "  1) DISCOVERY — pass `query`:\n"
-        "     session_search(query=\"auth refactor\", limit=3)\n"
-        "     Runs FTS5, dedupes hits by session lineage, and returns the top N "
-        "sessions. Adaptive detail is the default: the top-ranked result carries "
-        "full context, while lower-ranked results stay compact. Pass `detail=\"full\"` "
-        "to fully hydrate every result. Every result carries:\n"
-        "       - session_id, title, when, source\n"
-        "       - snippet: FTS5-highlighted match excerpt\n"
-        "       - detail: `full` or `compact`\n"
-        "       - bookend_start/bookend_end: the first/last 3 user+assistant messages "
-        "for full results; empty lists for compact results\n"
-        "       - messages: ±5 messages around the FTS5 match for full results; only "
-        "the flagged anchor message for compact results\n"
-        "       - match_message_id, messages_before, messages_after\n"
-        "     The top result's bookends + window let you reconstruct goal → match → "
-        "resolution immediately. Scroll a compact result when another session looks "
-        "more promising.\n\n"
-        "  2) SCROLL — pass `session_id` + `around_message_id`:\n"
-        "     session_search(session_id=\"...\", around_message_id=12345, window=10)\n"
-        "     Returns a window of ±`window` messages centered on the anchor. No FTS5, "
-        "no bookends — just the slice. Use after a discovery call when you need more "
-        "context than the ±5 default window.\n"
-        "       - To scroll FORWARD: pass messages[-1].id back as around_message_id.\n"
-        "       - To scroll BACKWARD: pass messages[0].id back as around_message_id.\n"
-        "       - The boundary message appears in both windows — orientation marker.\n"
-        "       - When messages_before or messages_after is < window, you're at the "
-        "start or end of the session.\n\n"
-        "  3) READ — pass `session_id` only (no around_message_id):\n"
-        "     session_search(session_id=\"...\", profile=\"work\")\n"
-        "     Dumps the whole session by id (first 20 + last 10 messages when "
-        "large). This is how you resolve an `@session:<profile>/<id>` link the "
-        "user dropped into the chat: split the value on `/` into profile + id "
-        "and call session_search(session_id=id, profile=profile).\n\n"
-        "  4) BROWSE — no args:\n"
-        "     session_search()\n"
-        "     Returns recent sessions chronologically: titles, previews, timestamps. "
-        "Use when the user asks \"what was I working on\" without naming a topic.\n\n"
-        "LINKING THE USER TO A SESSION\n\n"
-        "  When you refer the user to a session, write its `link` value inline in "
-        "your reply — every result carries one, e.g. "
-        "`@session:default/20260722_204335_d62c16`. Copy it verbatim; do not "
-        "reformat it as a markdown link or wrap it in backticks. Hermes renders "
-        "it as a link showing the session's title, so the link IS the title: "
-        "use it as a noun mid-sentence (\"that's @session:default/... — want me "
-        "to pick it up?\"), never alone on its own line, and never alongside the "
-        "title, id, or date spelled out — that shows the user the same session "
-        "twice.\n\n"
-        "FTS5 SYNTAX\n\n"
-        "  AND is the default — multi-word queries require all terms. Use OR explicitly "
-        "for broader recall (`alpha OR beta OR gamma`), quoted phrases for exact match "
-        "(`\"docker networking\"`), boolean (`python NOT java`), or prefix wildcards "
-        "(`deploy*`).\n\n"
-        "WHEN TO USE\n\n"
-        "  Reach for this on questions about Hermes conversation history itself, such "
-        "as \"what did we do about X\", \"where did we leave Y\", or \"find the "
-        "session where Z\". If the user provided a direct source identifier, inspect "
-        "that source first when accessible; session_search can then supply historical "
-        "context. The session DB carries what was said when; external tools show "
-        "current source/world state."
+        "Search or read Hermes conversation history. "
+        "Use query for discovery; no args to browse recent sessions; "
+        "session_id alone to read a session; session_id + around_message_id to scroll it. "
+        "Use history as prior context, not proof of current external state; inspect direct/live sources first when available. "
+        "Discovery supports FTS5 syntax: words imply AND; use OR, quoted phrases, NOT, or prefix*. "
+        "When referring to a result, copy its @session:<profile>/<id> link verbatim."
     ),
     "parameters": {
         "type": "object",
         "properties": {
             "query": {
                 "type": "string",
-                "description": (
-                    "Search query (discovery shape). Keywords, phrases, or boolean "
-                    "expressions to find in past sessions. Omit to browse recent "
-                    "sessions. Ignored when session_id + around_message_id are set "
-                    "(scroll shape)."
-                ),
+                "description": "FTS5 query for past sessions. Omit to browse recent sessions."
             },
             "limit": {
                 "type": "integer",
-                "description": (
-                    "Discovery shape only. Max sessions to return (default 3, max 10). "
-                    "Bump to 5–10 when the topic likely spans several sessions and you "
-                    "want to pick the right one to scroll into."
-                ),
-                "default": 3,
+                "description": "Maximum discovery results; default 3, max 10.",
+                "default": 3
             },
             "sort": {
                 "type": "string",
                 "enum": ["newest", "oldest"],
-                "description": (
-                    "Discovery shape only. Temporal bias on top of FTS5 ranking. Omit "
-                    "to keep relevance-only ordering (suitable for exploratory recall — "
-                    "\"what do we know about X\"). Set 'newest' for recency-shaped "
-                    "questions (\"where did we leave X\"). Set 'oldest' for "
-                    "origin-shaped questions (\"how did X start\"). Ignored in scroll "
-                    "and browse shapes."
-                ),
+                "description": "Optional recency bias for discovery."
             },
             "detail": {
                 "type": "string",
                 "enum": ["adaptive", "full"],
-                "description": (
-                    "Discovery shape only. 'adaptive' (default) fully hydrates the "
-                    "top-ranked result and returns only the exact anchor message for "
-                    "lower-ranked results. 'full' returns bookends and the complete "
-                    "anchored window for every result."
-                ),
-                "default": "adaptive",
+                "description": "Discovery detail. adaptive fully expands only the top result; full expands all.",
+                "default": "adaptive"
             },
             "session_id": {
                 "type": "string",
-                "description": (
-                    "Scroll shape. Session to read inside. Use the session_id returned "
-                    "from a prior discovery call. Must be paired with "
-                    "around_message_id."
-                ),
+                "description": "Session ID to read, or to scroll when paired with around_message_id."
             },
             "around_message_id": {
                 "type": "integer",
-                "description": (
-                    "Scroll shape. Message id to center the window on. From a discovery "
-                    "result use match_message_id, or any id seen in a prior window. To "
-                    "scroll forward pass the last window message's id; to scroll "
-                    "backward pass the first."
-                ),
+                "description": "Message ID to center a scroll window on. Use first/last returned ID to scroll backward/forward."
             },
             "window": {
                 "type": "integer",
-                "description": (
-                    "Scroll shape only. Messages to return on each side of the anchor "
-                    "(anchor itself always included). Clamped to [1, 20]. Default 5."
-                ),
-                "default": 5,
+                "description": "Messages on each side of scroll anchor; 1-20, default 5.",
+                "default": 5
             },
             "role_filter": {
                 "type": "string",
-                "description": (
-                    "Optional. Comma-separated roles to include. Discovery defaults to "
-                    "'user,assistant' (tool output is usually noise). Pass "
-                    "'user,assistant,tool' to include tool output (debugging tool "
-                    "behaviour) or 'tool' to search tool output only."
-                ),
+                "description": "Comma-separated roles to include, e.g. user,assistant,tool."
             },
             "profile": {
                 "type": "string",
-                "description": (
-                    "Optional. Read sessions from another Hermes profile's database "
-                    "(read-only). Use when resolving an `@session:<profile>/<id>` link: "
-                    "pass the profile segment here with session_id as the id segment. "
-                    "Omit to use the current profile."
-                ),
+                "description": "Optional Hermes profile for cross-profile session reads."
             },
         },
         "required": [],
--- a/tools/terminal_tool.py
+++ b/tools/terminal_tool.py
@@ -1075,16 +1075,15 @@
 
 
 # Tool description for LLM
-TERMINAL_TOOL_DESCRIPTION = """Execute shell commands on a Linux environment. Filesystem, current working directory, and exported environment variables persist between calls.
+TERMINAL_TOOL_DESCRIPTION = """Execute shell commands in a persistent Linux environment.
 
-Do NOT use cat/head/tail (use read_file), grep/rg/find/ls (use search_files), sed/awk (use patch), or echo/heredoc file creation (use write_file). Reserve terminal for: builds, installs, git, processes, scripts, network, package managers, and anything that needs a shell.
-NEVER pipe a build/test command through tail/head/cat to shorten output (e.g. `cargo build | tail -20`): output is auto-truncated with the full text saved to a file, and the pipe makes exit_code report the LAST pipeline command's status (tail's 0), masking real failures. Run the command bare; the same applies to `cmd || echo failed`, which also masks the exit code.
-Environment state persists: activate a virtualenv or export variables once per session, not before every command.
-
-Foreground (default): returns INSTANTLY when the command finishes, even with a high timeout — set timeout generously for long builds.
-Background: set background=true (returns a session_id). Pair with notify_on_complete=true for bounded tasks; leave silent only for servers/daemons that never exit. Never use nohup/setsid/trailing '&' — use background=true so Hermes tracks the process. After starting a server, verify readiness with a health check, then act in a separate call; no blind sleep loops. Manage with process(action="poll"/"wait").
-Working directory: use 'workdir' for per-command cwd. When a command changes the session cwd (cd, pushd), the result includes a "cwd" field — trust it instead of prefixing every command with 'cd'.
-PTY: set pty=true for interactive CLIs (they hang without it). Pipe git output to cat if it might page.
+Prefer file tools for reading, searching, and editing files; use terminal for builds, installs, git, processes, scripts, networking, and package managers.
+Environment state persists between calls.
+Run build/test commands directly so their real exit code is preserved; do not hide failures with output pipes or `|| echo`.
+Foreground commands return when finished; use a generous timeout when needed.
+For bounded long tasks use background=true with notify_on_complete=true. Use silent background jobs only for servers/daemons. Do not use nohup, setsid, or trailing '&'.
+Use the process tool to inspect/manage background jobs.
+Use workdir for a command-specific cwd and pty=true for interactive CLIs.
 """
 
 # Global state for environment lifecycle management
@@ -3869,36 +3868,36 @@
         "properties": {
             "command": {
                 "type": "string",
-                "description": "The command to execute on the VM"
+                "description": "Shell command to execute."
             },
             "background": {
                 "type": "boolean",
-                "description": "Run in the background, returning a session_id. Pair with notify_on_complete=true for anything with a defined end (tests, builds, deploys) — without it the process runs silently. Only servers/watchers/daemons that never exit should stay silent. Short commands: prefer foreground with a generous timeout.",
+                "description": "Run in background and return a session_id.",
                 "default": False
             },
             "timeout": {
                 "type": "integer",
-                "description": f"Max seconds to wait (default: 180, foreground max: {FOREGROUND_MAX_TIMEOUT}). Returns INSTANTLY when command finishes — set high for long tasks, you won't wait unnecessarily. Foreground timeout above {FOREGROUND_MAX_TIMEOUT}s is rejected; use background=true for longer commands.",
+                "description": f"Foreground timeout in seconds; max {FOREGROUND_MAX_TIMEOUT}. Use background for longer tasks.",
                 "minimum": 1
             },
             "workdir": {
                 "type": "string",
-                "description": "Working directory for this command (absolute path). Defaults to the session working directory."
+                "description": "Optional absolute working directory."
             },
             "pty": {
                 "type": "boolean",
-                "description": "Run in pseudo-terminal (PTY) mode for interactive CLI tools like Codex, Claude Code, or Python REPL. Only works with local and SSH backends. Default: false.",
+                "description": "Use a PTY for interactive CLI programs.",
                 "default": False
             },
             "notify_on_complete": {
                 "type": "boolean",
-                "description": "With background=true: get exactly one notification when the process exits. The right choice for nearly every bounded long task — set it and keep working. MUTUALLY EXCLUSIVE with watch_patterns (watch_patterns is dropped when both are set).",
+                "description": "For background jobs, notify once when the process exits. Mutually exclusive with watch_patterns.",
                 "default": False
             },
             "watch_patterns": {
                 "type": "array",
                 "items": {"type": "string"},
-                "description": "Strings to watch for in background output. ONLY for rare one-shot mid-process signals on processes that never exit (e.g. ['Application startup complete'] on a server). NOT for end-of-run markers (use notify_on_complete) and NOT for per-iteration patterns like 'ERROR' in loops — rate-limited to 1 notification/15s; repeated over-firing auto-disables it and falls back to notify-on-exit. When in doubt, use notify_on_complete. MUTUALLY EXCLUSIVE with notify_on_complete."
+                "description": "Background-output strings that trigger notifications. Use for long-running processes; mutually exclusive with notify_on_complete."
             }
         },
         "required": ["command"]
--- a/tools/file_tools.py
+++ b/tools/file_tools.py
@@ -2651,13 +2651,30 @@
 
 READ_FILE_SCHEMA = {
     "name": "read_file",
-    "description": "Read a text file with line numbers and pagination. Use this instead of cat/head/tail in terminal. Output format: 'LINE_NUM|CONTENT'. Suggests similar filenames if not found. Use offset and limit for large files. Reads exceeding ~100K characters are truncated on a line boundary and return a next_offset; continue with offset to read the rest. Jupyter notebooks (.ipynb), Word documents (.docx), and Excel workbooks (.xlsx) are auto-extracted to readable text; PDF, legacy Office (.doc/.ppt/.xls), OpenDocument, RTF, and EPUB convert too when the optional anydoc converter is available (auto-installed on first use where installs are permitted). PDF conversion reads the text layer only: scanned/image pages yield no text, and when many pages come back empty the output ends with an EXTRACTION COVERAGE WARNING listing the affected pages — follow its instructions (render pages with pdftoppm and inspect via vision_analyze, or OCR) instead of treating the extraction as complete. NOTE: Cannot read images or other binary files — use vision_analyze for images.",
+    "description": (
+        "Read text files with line numbers and pagination. Prefer over cat/head/tail. "
+        "Supports common document formats including docx/xlsx and text-layer PDFs. "
+        "Scanned/image PDFs may require vision or OCR. Images require vision_analyze."
+    ),
     "parameters": {
         "type": "object",
         "properties": {
-            "path": {"type": "string", "description": "Path to the file to read (absolute, relative, or ~/path)"},
-            "offset": {"type": "integer", "description": "Line number to start reading from (1-indexed, default: 1)", "default": 1, "minimum": 1},
-            "limit": {"type": "integer", "description": "Maximum number of lines to read (default: 2000, max: 2000). Reads are additionally capped at a ~100K-character budget with a next_offset continuation.", "default": 2000, "maximum": 2000}
+            "path": {
+                "type": "string",
+                "description": "File path."
+            },
+            "offset": {
+                "type": "integer",
+                "description": "Starting line, 1-indexed.",
+                "default": 1,
+                "minimum": 1
+            },
+            "limit": {
+                "type": "integer",
+                "description": "Maximum lines to return; use continuation offset for truncated reads.",
+                "default": 2000,
+                "maximum": 2000
+            }
         },
         "required": ["path"]
     }
@@ -2665,17 +2682,27 @@
 
 WRITE_FILE_SCHEMA = {
     "name": "write_file",
-    "description": "Write content to a file, completely replacing existing content. Use this instead of echo/cat heredoc in terminal. Creates parent directories automatically. OVERWRITES the entire file — use 'patch' for targeted edits. Auto-runs syntax checks on .py/.json/.yaml/.toml and other linted languages; only NEW errors introduced by this write are surfaced (pre-existing errors are filtered out). The result's verified:true means the on-disk content hash was confirmed — do NOT re-read the file to check the write landed.",
+    "description": (
+        "Write complete file contents, replacing any existing file. Creates parent directories. "
+        "Use patch for targeted edits. Syntax checks supported file types automatically; "
+        "verified=true confirms the write and does not require a read-back."
+    ),
     "parameters": {
         "type": "object",
         "properties": {
-            "path": {"type": "string", "description": "Path to the file to write (will be created if it doesn't exist, overwritten if it does)"},
-            "content": {"type": "string", "description": "Complete content to write to the file"},
+            "path": {
+                "type": "string",
+                "description": "File path to create or overwrite."
+            },
+            "content": {
+                "type": "string",
+                "description": "Complete file contents."
+            },
             "cross_profile": {
                 "type": "boolean",
-                "description": "Opt out of the cross-profile soft guard. Defaults to false. Set true ONLY after explicit user direction to edit another Hermes profile's skills/plugins/cron/memories — by default these writes are blocked with a warning because they affect a different profile than the one this session is running under.",
-                "default": False,
-            },
+                "description": "Allow writes to another Hermes profile only when explicitly requested.",
+                "default": False
+            }
         },
         "required": ["path", "content"]
     }
@@ -2684,13 +2711,8 @@
 PATCH_SCHEMA = {
     "name": "patch",
     "description": (
-        "Targeted find-and-replace edits in files. Use this instead of sed/awk in terminal. "
-        "Uses fuzzy matching (9 strategies) so minor whitespace/indentation differences won't break it. "
-        "Returns a unified diff. Auto-runs syntax checks after editing.\n\n"
-        "REPLACE MODE (mode='replace', default): find a unique string and replace it. "
-        "REQUIRED PARAMETERS: mode, path, old_string, new_string.\n"
-        "PATCH MODE (mode='patch'): apply V4A multi-file patches for bulk changes. "
-        "REQUIRED PARAMETERS: mode, patch."
+        "Edit files without rewriting them. replace mode finds and replaces text with fuzzy matching; "
+        "patch mode applies V4A multi-file patches. Returns a diff and runs syntax checks."
     ),
     "parameters": {
         "type": "object",
@@ -2698,54 +2720,89 @@
             "mode": {
                 "type": "string",
                 "enum": ["replace", "patch"],
-                "description": "Edit mode. 'replace' (default): requires path + old_string + new_string. 'patch': requires patch content only.",
-                "default": "replace",
+                "description": "replace uses path+old_string+new_string; patch uses patch content.",
+                "default": "replace"
             },
             "path": {
                 "type": "string",
-                "description": "REQUIRED when mode='replace'. File path to edit.",
+                "description": "File path for replace mode."
             },
             "old_string": {
                 "type": "string",
-                "description": "REQUIRED when mode='replace'. Exact text to find and replace. Must be unique in the file unless replace_all=true. Include surrounding context lines to ensure uniqueness.",
+                "description": "Text to replace; must be unique unless replace_all=true."
             },
             "new_string": {
                 "type": "string",
-                "description": "REQUIRED when mode='replace'. Changed replacement text; it must differ from old_string. Pass empty string '' to delete the matched text.",
+                "description": "Replacement text; empty string deletes the match."
             },
             "replace_all": {
                 "type": "boolean",
-                "description": "Replace all occurrences instead of requiring a unique match (default: false)",
-                "default": False,
+                "description": "Replace every occurrence.",
+                "default": False
             },
             "patch": {
                 "type": "string",
-                "description": "REQUIRED when mode='patch'. V4A format patch content. Format:\n*** Begin Patch\n*** Update File: path/to/file\n@@ context hint @@\n context line\n-removed line\n+added line\n*** End Patch",
+                "description": "V4A patch content for patch mode."
             },
             "cross_profile": {
                 "type": "boolean",
-                "description": "Opt out of the cross-profile soft guard. Defaults to false. Set true ONLY after explicit user direction to edit another Hermes profile's skills/plugins/cron/memories.",
-                "default": False,
-            },
+                "description": "Allow edits to another Hermes profile only when explicitly requested.",
+                "default": False
+            }
         },
-        "required": ["mode"],
-    },
+        "required": ["mode"]
+    }
 }
 
 SEARCH_FILES_SCHEMA = {
     "name": "search_files",
-    "description": "Search file contents or find files by name. Use this instead of grep/rg/find/ls in terminal. Ripgrep-backed, faster than shell equivalents.\n\nContent search (target='content'): Regex search inside files. Output modes: full matches with line numbers, file paths only, or match counts.\n\nFile search (target='files'): Find files by glob pattern (e.g., '*.py', '*config*'). Also use this instead of ls — results sorted by modification time.",
+    "description": (
+        "Search file contents or filenames. Prefer over grep/rg/find/ls. "
+        "target=content performs regex content search; target=files performs glob filename search."
+    ),
     "parameters": {
         "type": "object",
         "properties": {
-            "pattern": {"type": "string", "description": "Regex pattern for content search, or glob pattern (e.g., '*.py') for file search"},
-            "target": {"type": "string", "enum": ["content", "files"], "description": "'content' searches inside file contents, 'files' searches for files by name", "default": "content"},
-            "path": {"type": "string", "description": "Directory or file to search in (default: current working directory)", "default": "."},
-            "file_glob": {"type": "string", "description": "Filter files by pattern in grep mode (e.g., '*.py' to only search Python files)"},
-            "limit": {"type": "integer", "description": "Maximum number of results to return (default: 50)", "default": 50},
-            "offset": {"type": "integer", "description": "Skip first N results for pagination (default: 0)", "default": 0},
-            "output_mode": {"type": "string", "enum": ["content", "files_only", "count"], "description": "Output format for grep mode: 'content' shows matching lines with line numbers, 'files_only' lists file paths, 'count' shows match counts per file", "default": "content"},
-            "context": {"type": "integer", "description": "Number of context lines before and after each match (grep mode only)", "default": 0}
+            "pattern": {
+                "type": "string",
+                "description": "Regex for content search or glob for file search."
+            },
+            "target": {
+                "type": "string",
+                "enum": ["content", "files"],
+                "description": "Search contents or filenames.",
+                "default": "content"
+            },
+            "path": {
+                "type": "string",
+                "description": "Directory or file to search.",
+                "default": "."
+            },
+            "file_glob": {
+                "type": "string",
+                "description": "Optional filename filter for content search."
+            },
+            "limit": {
+                "type": "integer",
+                "description": "Maximum results.",
+                "default": 50
+            },
+            "offset": {
+                "type": "integer",
+                "description": "Results to skip for pagination.",
+                "default": 0
+            },
+            "output_mode": {
+                "type": "string",
+                "enum": ["content", "files_only", "count"],
+                "description": "Return matching lines, filenames only, or counts.",
+                "default": "content"
+            },
+            "context": {
+                "type": "integer",
+                "description": "Context lines around content matches.",
+                "default": 0
+            }
         },
         "required": ["pattern"]
     }
--- a/tools/delegate_tool.py
+++ b/tools/delegate_tool.py
@@ -4601,74 +4601,33 @@
 
 
 def _build_top_level_description() -> str:
-    """Compose the delegate_task tool description.
-
-    Deliberately carries ONLY guidance that exists nowhere else in the
-    schema. Batch/concurrency limits live in the 'tasks' parameter
-    description and the nesting clause lives in the 'role' parameter
-    description (both rebuilt per get_definitions() call with the user's
-    actual delegation.max_concurrent_children / max_spawn_depth), so the
-    top-level text stays static and duplication-free. If you add text
-    here, check it is not already stated in a parameter description.
-    """
+    """Compact runtime description for delegate_task."""
     return (
-        "Spawn subagents in isolated contexts; each gets its own conversation, "
-        "terminal session, and toolset, and only its final summary returns to "
-        "you. Provide 'goal' for a single task or 'tasks' for a parallel batch "
-        "(limits and nesting rules are in the parameter descriptions).\n\n"
-        "Runs in the background: dispatch returns immediately with live "
-        "transcript paths, and the completed result (one consolidated message "
-        "for a batch) re-enters the conversation on its own. Do NOT wait or "
-        "poll; continue other work.\n\n"
-        "LIVE ORCHESTRATION: while children run, this tool also controls "
-        "them — action='list' (live children + ids), action='steer' "
-        "(subagent_id + message, redirect without stopping), action='stop' "
-        "(subagent_id, end early; partial result still returns). Steer when "
-        "a live transcript shows a child drifting.\n\n"
-        "USE FOR: reasoning-heavy subtasks, work that would flood your context "
-        "with intermediate data, or independent parallel workstreams.\n"
-        "DO NOT USE FOR (use these instead):\n"
-        "- Mechanical multi-step work with no reasoning needed -> execute_code\n"
-        "- A single tool call -> call the tool directly\n"
-        "- Tasks needing user interaction -> subagents cannot ask questions\n"
-        "- Durable work that must survive this session -> cronjob or "
-        "terminal(background=True, notify_on_complete=True); /stop, /new, or "
-        "process exit discards running subagents.\n\n"
-        "RULES:\n"
-        "- Children know nothing of this conversation: pass everything needed "
-        "via 'context', including any required output language, tone, or "
-        "style (e.g. \"respond in Chinese\").\n"
-        "- Child summaries are SELF-REPORTS, not verified facts: a child "
-        "claiming \"uploaded successfully\" or \"file written\" may be wrong. "
-        "For external side effects (uploads, remote writes, publishing), "
-        "require a verifiable handle (URL, ID, absolute path) and verify it "
-        "yourself — fetch the URL, stat the file, read back the content — "
-        "before telling the user the operation succeeded.\n"
-        "- Leaf children (the default) cannot call delegate_task, clarify, "
-        "memory, send_message, or cronjob; orchestrators regain only "
-        "delegate_task.\n"
-        "- Children inherit the parent model and fallback chain unless pinned "
-        "globally via delegation.provider / delegation.model in config.yaml. "
-        "Results are returned as an array, one entry per task."
+        "Spawn isolated subagents. Use goal for one task or tasks for a parallel batch. "
+        "Top-level delegations run in the background and results return automatically; do not poll. "
+        "Use action=list/steer/stop to manage running children. "
+        "Children do not know the parent conversation, so provide all needed context. "
+        "Use delegation for reasoning-heavy or independent parallel work; use direct tools or "
+        "execute_code for simple mechanical work. Subagents cannot ask the user questions. "
+        "Verify child-reported external side effects before claiming success. "
+        "Children inherit the parent model unless delegation provider/model is pinned."
     )
 
 
 def _build_tasks_param_description() -> str:
-    """Compose the 'tasks' parameter description with current concurrency limit."""
+    """Compact batch description with current concurrency limit."""
     try:
         max_children = _get_max_concurrent_children()
     except Exception:
         max_children = _DEFAULT_MAX_CONCURRENT_CHILDREN
     return (
-        f"Batch mode: tasks to run in parallel (up to {max_children} for this "
-        f"user, set via delegation.max_concurrent_children). Each gets "
-        "its own subagent with isolated context and terminal session. "
-        "When provided, top-level goal/context/role are ignored."
+        f"Parallel batch of up to {max_children} isolated subagents. "
+        "When tasks is used, top-level goal/context/role are ignored."
     )
 
 
 def _build_role_param_description() -> str:
-    """Compose the 'role' parameter description with current spawn-depth limit."""
+    """Compact role description with current nesting configuration."""
     try:
         max_depth = _get_max_spawn_depth()
     except Exception:
@@ -4679,28 +4638,14 @@
         orchestrator_on = True
 
     if max_depth >= 2 and orchestrator_on:
-        nesting_note = (
-            f"Nesting IS enabled for this user (max_spawn_depth={max_depth}): "
-            f"orchestrator children can themselves delegate up to {max_depth - 1} "
-            "more level(s) deep."
-        )
-    elif max_depth >= 2 and not orchestrator_on:
-        nesting_note = (
-            "Nesting is currently disabled "
-            "(delegation.orchestrator_enabled=false); 'orchestrator' is "
-            "silently forced to 'leaf'."
-        )
-    else:
-        nesting_note = (
-            f"Nesting is OFF for this user (max_spawn_depth={max_depth}); "
-            "'orchestrator' is silently forced to 'leaf'. Raise "
-            "delegation.max_spawn_depth in config.yaml to enable."
+        return (
+            f"Child role: leaf (default, cannot delegate) or orchestrator "
+            f"(may delegate; max_spawn_depth={max_depth})."
         )
 
     return (
-        "Role of the child agent. 'leaf' (default) = focused "
-        "worker, cannot delegate further. 'orchestrator' = can "
-        f"use delegate_task to spawn its own workers. {nesting_note}"
+        f"Child role. leaf is the effective role; orchestrator is disabled "
+        f"(max_spawn_depth={max_depth})."
     )
 
 
--- a/tools/skill_manager_tool.py
+++ b/tools/skill_manager_tool.py
@@ -1710,38 +1710,10 @@
 SKILL_MANAGE_SCHEMA = {
     "name": "skill_manage",
     "description": (
-        "Manage skills (create, update, delete). Skills are your procedural "
-        "memory — reusable approaches for recurring task types. "
-        f"New skills go to {display_hermes_home()}/skills/; existing skills can be modified wherever they live.\n\n"
-        "Actions: create (full SKILL.md + optional category), "
-        "patch (old_string/new_string — preferred for fixes), "
-        "edit (full SKILL.md rewrite — major overhauls only), "
-        "delete, write_file, remove_file.\n\n"
-        "On delete, pass `absorbed_into=<umbrella>` when you're merging this "
-        "skill's content into another one, or `absorbed_into=\"\"` when you're "
-        "pruning it with no forwarding target. This lets the curator tell "
-        "consolidation from pruning without guessing, so downstream consumers "
-        "(cron jobs that reference the old skill name, etc.) get updated "
-        "correctly. The target you name in `absorbed_into` must already "
-        "exist — create/patch the umbrella first, then delete.\n\n"
-        "Create when: complex task succeeded (5+ calls), errors overcome, "
-        "user-corrected approach worked, non-trivial workflow discovered, "
-        "or user asks you to remember a procedure.\n"
-        "Update when: instructions stale/wrong, OS-specific failures, "
-        "missing steps or pitfalls found during use. "
-        "If you used a skill and hit issues not covered by it, patch it immediately.\n\n"
-        "After difficult/iterative tasks, offer to save as a skill. "
-        "Skip for simple one-offs. Confirm with user before creating/deleting.\n\n"
-        "Good skills: trigger conditions, numbered steps with exact commands, "
-        "pitfalls section, verification steps. Use skill_view() to see format examples.\n\n"
-        "Description: long descriptions are truncated to the first 57 chars "
-        "plus '...' in the system prompt skill index; longer text is visible "
-        "via skills_list/skill_view. Keep the trigger self-contained in that "
-        "first 57-char window: 'Use when <trigger>. <one-line behavior>.'\n\n"
-        "Pinned skills are protected from deletion only — skill_manage(action='delete') "
-        "will refuse with a message pointing the user to `hermes curator unpin <name>`. "
-        "Patches and edits go through on pinned skills so you can still improve them as "
-        "pitfalls come up; pin only guards against irrecoverable loss."
+        "Create, patch, edit, delete, or manage files within Hermes skills. "
+        "Prefer patch for targeted updates and edit for full rewrites. "
+        "Confirm before creating or deleting skills. "
+        "For delete, absorbed_into names the replacement skill, or empty string means prune."
     ),
     "parameters": {
         "type": "object",
@@ -1749,80 +1721,48 @@
             "action": {
                 "type": "string",
                 "enum": ["create", "patch", "edit", "delete", "write_file", "remove_file"],
-                "description": "The action to perform."
+                "description": "Skill-management action."
             },
             "name": {
                 "type": "string",
-                "description": (
-                    "Skill name (lowercase, hyphens/underscores, max 64 chars). "
-                    "Must match an existing skill for patch/edit/delete/write_file/remove_file."
-                )
+                "description": "Skill name; existing skill required except for create."
             },
             "content": {
                 "type": "string",
-                "description": (
-                    "Full SKILL.md content (YAML frontmatter + markdown body). "
-                    "Required for 'create' and 'edit'. For 'edit', read the skill "
-                    "first with skill_view() and provide the complete updated text."
-                )
+                "description": "Complete SKILL.md content for create or edit."
             },
             "old_string": {
                 "type": "string",
-                "description": (
-                    "Text to find in the file (required for 'patch'). Must be unique "
-                    "unless replace_all=true. Include enough surrounding context to "
-                    "ensure uniqueness."
-                )
+                "description": "Text to replace for patch; must be unique unless replace_all=true."
             },
             "new_string": {
                 "type": "string",
-                "description": (
-                    "Replacement text (required for 'patch'); must differ from "
-                    "old_string. Can be empty string to delete the matched text."
-                )
+                "description": "Replacement text for patch; empty string deletes the match."
             },
             "replace_all": {
                 "type": "boolean",
-                "description": "For 'patch': replace all occurrences instead of requiring a unique match (default: false)."
+                "description": "Replace every matching occurrence in patch mode.",
+                "default": False
             },
             "category": {
                 "type": "string",
-                "description": (
-                    "Optional category/domain for organizing the skill (e.g., 'devops', "
-                    "'data-science', 'mlops'). Creates a subdirectory grouping. "
-                    "Only used with 'create'."
-                )
+                "description": "Optional category for a newly created skill."
             },
             "file_path": {
                 "type": "string",
-                "description": (
-                    "Path to a supporting file within the skill directory. "
-                    "For 'write_file'/'remove_file': required, must be under references/, "
-                    "templates/, scripts/, or assets/. "
-                    "For 'patch': optional, defaults to SKILL.md if omitted."
-                )
+                "description": "Supporting-file path, or optional patch target; defaults to SKILL.md for patch."
             },
             "file_content": {
                 "type": "string",
-                "description": "Content for the file. Required for 'write_file'."
+                "description": "Content for write_file."
             },
             "absorbed_into": {
                 "type": "string",
-                "description": (
-                    "For 'delete' only — declares intent so the curator can "
-                    "tell consolidation from pruning without guessing. "
-                    "Pass the umbrella skill name when this skill's content "
-                    "was merged into another (the target must already exist). "
-                    "Pass an empty string when the skill is truly stale and "
-                    "being pruned with no forwarding target. Omitting the arg "
-                    "on delete is supported for backward compatibility but "
-                    "downstream tooling (e.g. cron-job skill reference "
-                    "rewriting) will have to guess at intent."
-                )
-            },
+                "description": "For delete: replacement skill name, or empty string when pruning with no replacement."
+            }
         },
-        "required": ["action", "name"],
-    },
+        "required": ["action", "name"]
+    }
 }
 
 
--- a/tools/browser_use_cli.py
+++ b/tools/browser_use_cli.py
@@ -675,62 +675,27 @@
 
 # The tool description is the CLI's skill, fetched from browser-use skill
 _HEADER_BASE = (
-    "Drive a real web browser via the Browser Use CLI. The `code` argument "
-    "is piped verbatim to the `browser-use` CLI on stdin and executed as "
-    "full Python (standard library available) with the CLI's pre-imported "
-    "browser helpers; stdout comes back in the result. Start `code` with a "
-    "one-line comment describing the step for the user in plain, "
-    "non-technical language, max 60 chars (e.g. `# Searching Amazon for "
-    "paper towels`) — the UI displays it as the step label.\n\n"
-    "STATE: the browser session and the workspace persist across calls; "
-    "Python variables do NOT (each call is a fresh interpreter). The "
-    "workspace is a stable directory — path in $BH_AGENT_WORKSPACE and "
-    "returned as `workspace` in every result. For multi-item tasks "
-    "('collect all N products / every entry / the full table'), append each "
-    "batch to a JSON/CSV file in the workspace as you go, then read it back "
-    "to assemble the final answer; define reusable functions in "
-    "agent_helpers.py there — the harness auto-imports it into every call. "
-    "Do aggregation in code, not in your head: dedupe, count, sort, and "
-    "format with Python inside the exec. Before giving a final answer on a "
-    "multi-item task, verify the collected count against what was asked "
-    "and go back for anything missing.\n\n"
-    "Batch each sub-procedure (navigate, wait, extract, act) into one call "
-    "— do not spend a call per action — but for long extractions prefer "
-    "several medium calls that append to workspace files over one giant "
-    "call, so progress survives timeouts. For an isolated concurrent "
-    "browser session (parallel tasks that must not share tabs), pass "
-    "session=<name> (never BU_NAME env syntax) and reuse the same name on "
-    "every related call."
+    "Drive a real browser by executing Python with pre-imported browser helpers. "
+    "stdout is returned. Begin code with a short comment describing the step. "
+    "Browser state and workspace persist across calls; Python variables do not. "
+    "For multi-item work, collect/aggregate data in workspace files or Python rather than memory. "
+    "Batch related browser actions into calls and reuse session=<name> for isolated persistent sessions."
 )
 
 _HEADER_VISION = (
-    " Screenshots are attached to your context automatically: when the exec "
-    "output contains a capture_screenshot() path, the image arrives with "
-    "this tool's result and you inspect it directly with your own vision — "
-    "never send browser screenshots to a separate vision tool."
+    " Screenshots returned by capture_screenshot() are attached automatically; inspect them directly."
 )
 
 _HEADER_TEXT_ONLY = (
-    " Your model cannot view images, so work text-first: page_info() for "
-    "state, js() for reading/extracting DOM text, fill_input(selector, "
-    "text) for inputs, and js(\"document.querySelector('…').click()\") for "
-    "clicks — skip the screenshot-driven workflow described below."
+    " This model cannot inspect screenshots; use page_info(), js(), and DOM-based interaction."
 )
 
-_DESCRIPTION_HEADER = _HEADER_BASE  # back-compat alias for external imports
-
-# NOTE: browser_exec is additionally gated at tool-definition time — sessions
-# whose resolved toolsets do not include ``terminal`` never see it (see
-# model_tools._compute_tool_definitions). The check_fn registered below only
-# answers "is Browser Use mode configured"; surface policy lives with the
-# session, not in the process-wide TTL-cached check_fn.
-
+_DESCRIPTION_HEADER = _HEADER_BASE
 
 def _description_header() -> str:
-    """Header tailored to whether the active model can see images natively"""
+    """Header tailored to whether the active model can see images natively."""
     try:
         from tools.vision_tools import _should_use_native_vision_fast_path
-
         if _should_use_native_vision_fast_path():
             return _HEADER_BASE + _HEADER_VISION
     except Exception:
@@ -740,30 +705,13 @@
 _skill_text_cache: Optional[str] = None
 _skill_text_fetched = False
 
-# Pinned quick-reference for the CLI's pre-imported helpers. Replaces the
-# live ``browser-use skill`` fetch: embedding whatever text the installed CLI
-# version prints would ship uncontrolled third-party content into every
-# session's system-side schema (version drift across machines, supply-chain
-# exposure, and a byte-unstable prompt). A/B benchmarked Aug 2026 (108 runs,
-# opus-4.8 + kimi-k3, 6 multi-step tasks x 3 reps): header-only schema went
-# 36/36 vs 36/36 for the full skill dump at ~equal tokens (-60% vs the
-# legacy browser_* toolset either way). The pinned digest below keeps the
-# first-call reliability of the helper names without the 7.7KB dump.
 _HELPERS_DIGEST = (
-    "\n\nHELPERS (pre-imported): new_tab(url) opens/navigates (use for the "
-    "FIRST navigation), goto_url(url) navigates the current tab, "
-    "wait_for_load() after navigation, page_info() summarizes the current "
-    "page state, js(expr) evaluates a JS expression and returns its value "
-    "(js('document.title'); wrap function bodies as js('(() => {...})()') — "
-    "a bare '() => {...}' returns the function itself, uncalled), "
-    "fill_input(selector, text) types into inputs, click_at_xy(x, y) clicks "
-    "viewport coordinates, capture_screenshot() saves and prints a "
-    "screenshot path, cdp('Domain.method', **kwargs) is raw CDP — "
-    "cdp('Accessibility.getFullAXTree')['nodes'] lists every element's "
-    "role/name/backendDOMNodeId (filter in Python before printing; it is "
-    "thousands of nodes), then cdp('DOM.getBoxModel', backendNodeId=n) gives "
-    "click coordinates. ensure_real_tab() recovers from a stale/internal "
-    "tab. Login walls: stop and ask the user; never guess credentials."
+    "\n\nHelpers: new_tab(url), goto_url(url), wait_for_load(), page_info(), "
+    "js(expr), fill_input(selector,text), click_at_xy(x,y), capture_screenshot(), "
+    "cdp(method,**kwargs), ensure_real_tab(). "
+    "Use new_tab for first navigation and wait_for_load after navigation. "
+    "Use js for DOM extraction/actions and CDP when lower-level browser access is needed. "
+    "If login credentials are required, ask the user; never guess them."
 )
 
 
--- a/tools/memory_tool.py
+++ b/tools/memory_tool.py
@@ -1198,26 +1198,10 @@
 MEMORY_SCHEMA = {
     "name": "memory",
     "description": (
-        "Save durable facts to persistent memory that survive across sessions. Memory is "
-        "injected into every future turn, so keep entries compact and high-signal.\n\n"
-        "HOW: make ALL your changes in ONE call via an 'operations' array (each item: "
-        "{action, content?, old_text?}). The batch applies atomically and the char limit is "
-        "checked only on the FINAL result — so a single call can remove/replace stale entries "
-        "to free room AND add new ones, even when an add alone would overflow. The response "
-        "reports current/limit chars and confirms completion; one batch call finishes the "
-        "update, so don't repeat it. Use the bare action/content/old_text fields only for a "
-        "single lone change.\n\n"
-        "WHEN: save proactively when the user states a preference, correction, or personal "
-        "detail, or you learn a stable fact about their environment, conventions, or workflow. "
-        "Priority: user preferences & corrections > environment facts > procedures. The best "
-        "memory stops the user repeating themselves.\n\n"
-        "IF FULL: an add is rejected with the current entries shown. Reissue as ONE batch that "
-        "removes or shortens enough stale entries and adds the new one together.\n\n"
-        "TARGETS: 'user' = who the user is (name, role, preferences, style). 'memory' = your "
-        "notes (environment, conventions, tool quirks, lessons).\n\n"
-        "SKIP: trivial/obvious info, easily re-discovered facts, raw data dumps, task progress, "
-        "completed-work logs, temporary TODO state (use session_search for those). Reusable "
-        "procedures belong in a skill, not memory."
+        "Save compact, durable facts across sessions. "
+        "Use target=user for user profile/preferences and target=memory for environment, conventions, and durable notes. "
+        "Prefer one operations batch for multiple changes; it applies atomically against the final size limit. "
+        "Save stable high-value facts, not temporary task state, raw dumps, or completed-work logs."
     ),
     "parameters": {
         "type": "object",
@@ -1225,46 +1209,54 @@
             "action": {
                 "type": "string",
                 "enum": ["add", "replace", "remove"],
-                "description": "The action to perform (single-op shape). Omit when using 'operations'."
+                "description": "Single-operation action; omit when using operations."
             },
             "target": {
                 "type": "string",
                 "enum": ["memory", "user"],
-                "description": "Which memory store: 'memory' for personal notes, 'user' for user profile."
+                "description": "Memory store to modify."
             },
             "content": {
                 "type": "string",
-                "description": "The entry content. Required for 'add' and 'replace' (single-op shape). Alias: 'new_text' is also accepted (mirrors old_text)."
+                "description": "Content for add/replace."
             },
             "old_text": {
                 "type": "string",
-                "description": "REQUIRED for 'replace' and 'remove' (single-op shape): a short unique substring identifying the existing entry to modify. Omit only for 'add'."
+                "description": "Unique existing substring for replace/remove."
             },
             "new_text": {
                 "type": "string",
-                "description": "Alias for 'content' (single-op shape). Provided so the replace/remove old_text/new_text pairing works; if both are set, 'content' wins."
+                "description": "Alias for content."
             },
             "operations": {
                 "type": "array",
-                "description": (
-                    "Batch shape: a list of operations applied atomically in one call "
-                    "against the final char budget. Preferred when making multiple changes "
-                    "or consolidating to make room. Each item is {action, content?, old_text?}."
-                ),
+                "description": "Atomic batch of add/replace/remove operations.",
                 "items": {
                     "type": "object",
                     "properties": {
-                        "action": {"type": "string", "enum": ["add", "replace", "remove"]},
-                        "content": {"type": "string", "description": "Entry content for add/replace. Alias: 'new_text'."},
-                        "new_text": {"type": "string", "description": "Alias for 'content' in a batch op."},
-                        "old_text": {"type": "string", "description": "Substring identifying the entry for replace/remove."},
+                        "action": {
+                            "type": "string",
+                            "enum": ["add", "replace", "remove"]
+                        },
+                        "content": {
+                            "type": "string",
+                            "description": "Content for add/replace."
+                        },
+                        "new_text": {
+                            "type": "string",
+                            "description": "Alias for content."
+                        },
+                        "old_text": {
+                            "type": "string",
+                            "description": "Existing substring for replace/remove."
+                        }
                     },
-                    "required": ["action"],
-                },
-            },
+                    "required": ["action"]
+                }
+            }
         },
-        "required": ["target"],
-    },
+        "required": ["target"]
+    }
 }
 
 
--- a/tools/code_execution_tool.py
+++ b/tools/code_execution_tool.py
@@ -2048,28 +2048,13 @@
 # Per-tool documentation lines for the execute_code description.
 # Ordered to match the canonical display order.
 _TOOL_DOC_LINES = [
-    ("web_search",
-     "  web_search(query: str, limit: int = 5) -> dict\n"
-     "    Returns {\"data\": {\"web\": [{\"url\", \"title\", \"description\"}, ...]}}"),
-    ("web_extract",
-     "  web_extract(urls: list[str], char_limit: int = None) -> dict\n"
-     "    Returns {\"results\": [{\"url\", \"title\", \"content\", \"error\"}, ...]} where content is markdown.\n"
-     "    No LLM summarization. Pages over char_limit (default 15000) are head+tail truncated; full text stored on disk (path in the content footer)."),
-    ("read_file",
-     "  read_file(path: str, offset: int = 1, limit: int = 2000) -> dict\n"
-     "    Lines are 1-indexed. Returns {\"content\": \"...\", \"total_lines\": N}"),
-    ("write_file",
-     "  write_file(path: str, content: str) -> dict\n"
-     "    Always overwrites the entire file."),
-    ("search_files",
-     "  search_files(pattern: str, target=\"content\", path=\".\", file_glob=None, limit=50) -> dict\n"
-     "    target: \"content\" (search inside files) or \"files\" (find files by name). Returns {\"matches\": [...]}"),
-    ("patch",
-     "  patch(path: str, old_string: str, new_string: str, replace_all: bool = False) -> dict\n"
-     "    Replaces old_string with new_string in the file."),
-    ("terminal",
-     "  terminal(command: str, timeout=None, workdir=None) -> dict\n"
-     "    Foreground only (no background/pty). Returns {\"output\": \"...\", \"exit_code\": N}"),
+    ("web_search", "web_search(query, limit=5) -> search results"),
+    ("web_extract", "web_extract(urls, char_limit=None) -> extracted markdown"),
+    ("read_file", "read_file(path, offset=1, limit=2000) -> file content"),
+    ("write_file", "write_file(path, content) -> overwrite file"),
+    ("search_files", "search_files(pattern, target='content', path='.', file_glob=None, limit=50) -> matches"),
+    ("patch", "patch(path, old_string, new_string, replace_all=False) -> edit file"),
+    ("terminal", "terminal(command, timeout=None, workdir=None) -> foreground command result"),
 ]
 
 
@@ -2121,22 +2106,13 @@
         )
 
     description = (
-        "Run a Python script that calls Hermes tools programmatically. "
-        "Use when you need 3+ tool calls with logic between them: "
-        "filtering/reducing large outputs before they enter context, "
-        "conditional branching, or loops (N pages/files, retry on failure). "
-        "Use normal tool calls for single calls, results you must reason "
-        "over in full, or anything needing user interaction.\n\n"
-        f"Available via `from hermes_tools import ...`:\n\n"
-        f"{tool_lines}\n\n"
-        "Limits: 5-minute timeout, 50KB stdout cap, max 50 tool calls per script. "
-        "terminal() is foreground-only (no background or pty).\n\n"
-        f"{cwd_note}\n\n"
-        "Print your final result to stdout; stdlib (json, re, csv, datetime, ...) "
-        "is available for processing.\n\n"
-        "Built-in helpers (no import): json_parse(text) — tolerant json.loads for "
-        "terminal() output; shell_quote(s) — shlex.quote for dynamic shell args; "
-        "retry(fn, max_attempts=3, delay=2) — exponential backoff for transient failures."
+        "Run Python that calls Hermes tools programmatically. "
+        "Use for loops, branching, retries, or 3+ related tool calls where intermediate "
+        "results should be processed before entering context. Use normal tools for simple calls.\n\n"
+        f"Available via `from hermes_tools import ...`:\n{tool_lines}\n\n"
+        "Limits: 5 minutes, 50KB stdout, 50 tool calls. terminal() is foreground-only. "
+        f"{cwd_note} Print the final result to stdout. "
+        "Helpers: json_parse(), shell_quote(), retry()."
     )
 
     return {
--- a/tools/web_tools.py
+++ b/tools/web_tools.py
@@ -1531,17 +1531,17 @@
 
 WEB_SEARCH_SCHEMA = {
     "name": "web_search",
-    "description": "Search the web for information. Returns up to 5 results by default with titles, URLs, and descriptions. The query is passed through to the configured backend, so operators such as site:domain, filetype:pdf, intitle:word, -term, and \"exact phrase\" may work when the backend supports them.",
+    "description": "Search the web and return titles, URLs, and snippets. Backend-supported search operators may be used.",
     "parameters": {
         "type": "object",
         "properties": {
             "query": {
                 "type": "string",
-                "description": "The search query to look up on the web. You may include backend-supported operators such as site:example.com, filetype:pdf, intitle:word, -term, or \"exact phrase\"."
+                "description": "Web search query."
             },
             "limit": {
                 "type": "integer",
-                "description": "Maximum number of results to return. Defaults to 5.",
+                "description": "Maximum results.",
                 "minimum": 1,
                 "maximum": 100,
                 "default": 5
@@ -1553,19 +1553,22 @@
 
 WEB_EXTRACT_SCHEMA = {
     "name": "web_extract",
-    "description": "Extract content from web page URLs. Returns clean page content in markdown/text (no LLM summarization — fast). Also works with PDF URLs (arxiv papers, documents) — pass the PDF link directly. Pages within the char budget (default 15000) return whole; larger pages return a head+tail window with a footer telling you the full text's saved file path and the read_file call to page through the omitted middle. Inline images appear as [IMAGE: alt] placeholders; real image URLs are kept as links. If a URL fails or times out, use the browser tool instead.",
+    "description": (
+        "Extract webpage or PDF content as markdown/text without LLM summarization. "
+        "Long pages may be truncated with full text saved to disk. Use browser if extraction fails."
+    ),
     "parameters": {
         "type": "object",
         "properties": {
             "urls": {
                 "type": "array",
                 "items": {"type": "string"},
-                "description": "List of URLs to extract content from (max 5 URLs per call)",
+                "description": "URLs to extract; max 5.",
                 "maxItems": 5
             },
             "char_limit": {
                 "type": "integer",
-                "description": "Optional per-page character budget sent back (default 15000). Pages larger than this are head+tail truncated with the full text stored to disk. Raise it when you need more of a long page inline.",
+                "description": "Optional per-page returned character budget.",
                 "minimum": 2000
             }
         },
@@ -1573,6 +1576,7 @@
     }
 }
 
+
 registry.register(
     name="web_search",
     toolset="web",
--- a/tools/todo_tool.py
+++ b/tools/todo_tool.py
@@ -294,44 +294,31 @@
 TODO_SCHEMA = {
     "name": "todo",
     "description": (
-        "Manage your task list for the current session. Use for complex tasks "
-        "with 3+ steps or when the user provides multiple tasks. "
-        "For 'all N items' tasks, enumerate every instance as its own checklist "
-        "item so none are silently dropped. "
-        "Call with no parameters to read the current list.\n\n"
-        "Writing:\n"
-        "- Provide 'todos' array to create/update items\n"
-        "- merge=false (default): replace the entire list with a fresh plan\n"
-        "- merge=true: update existing items by id, add any new ones\n\n"
-        "Each item: {id: string, content: string, "
-        "status: pending|in_progress|completed|cancelled}\n"
-        "List order is priority. Only ONE item in_progress at a time.\n"
-        "Mark an item completed only after the work is verified done, never "
-        "based on intent. If something fails, "
-        "cancel it and add a revised item.\n\n"
-        "Always returns the full current list."
+        "Manage the current session task list. Omit todos to read it. "
+        "Use todos to replace/update the list; merge=true updates by id instead of replacing. "
+        "Statuses: pending, in_progress, completed, cancelled. Keep at most one item in_progress."
     ),
     "parameters": {
         "type": "object",
         "properties": {
             "todos": {
                 "type": "array",
-                "description": "Task items to write. Omit to read current list.",
+                "description": "Task items to write; omit to read the list.",
                 "items": {
                     "type": "object",
                     "properties": {
                         "id": {
                             "type": "string",
-                            "description": "Unique item identifier"
+                            "description": "Item id."
                         },
                         "content": {
                             "type": "string",
-                            "description": "Task description"
+                            "description": "Task description."
                         },
                         "status": {
                             "type": "string",
                             "enum": ["pending", "in_progress", "completed", "cancelled"],
-                            "description": "Current status"
+                            "description": "Task status."
                         }
                     },
                     "required": ["id", "content", "status"]
@@ -339,10 +326,7 @@
             },
             "merge": {
                 "type": "boolean",
-                "description": (
-                    "true: update existing items by id, add new ones. "
-                    "false (default): replace the entire list."
-                ),
+                "description": "Update existing items by id instead of replacing the list.",
                 "default": False
             }
         },
HERMES_TOOL_PATCH

  log "Checking source patch compatibility"
  if ! patch --dry-run --batch --forward -p1 -d "$HERMES_REPO" < "$patchfile" >/dev/null; then
    rm -f "$patchfile"
    die "Source patch does not match this Hermes build. No source files were changed."
  fi

  log "Applying compact tool-schema descriptions"
  patch --batch --forward -p1 -d "$HERMES_REPO" < "$patchfile" >/dev/null
  rm -f "$patchfile"
}

patch_config() {
  log "Updating config.yaml without changing provider/model settings"
  HERMES_HOME="$HERMES_HOME" DISABLED_SKILLS="${DISABLED_SKILLS[*]}" "$PYTHON" <<'PYCFG'
import os
from pathlib import Path
import yaml

home = Path(os.environ["HERMES_HOME"])
path = home / "config.yaml"
cfg = yaml.safe_load(path.read_text()) or {}

agent = cfg.setdefault("agent", {})
agent["execution_guidance"] = False
agent.pop("personalities", None)

platform_toolsets = cfg.setdefault("platform_toolsets", {})
platform_toolsets["cli"] = [
    "browser", "code_execution", "cronjob", "delegation", "file",
    "image_gen", "memory", "session_search", "skills", "terminal",
    "todo", "video", "vision", "web",
]

skills = cfg.setdefault("skills", {})
pd = skills.setdefault("platform_disabled", {})
disabled = list(pd.get("cli") or [])
for name in os.environ["DISABLED_SKILLS"].split():
    if name not in disabled:
        disabled.append(name)
pd["cli"] = disabled

path.write_text(yaml.safe_dump(cfg, sort_keys=False, allow_unicode=True))
PYCFG
}

patch_soul() {
  local soul="$HERMES_HOME/SOUL.md"
  log "Adding compact execution guidance to SOUL.md"
  touch "$soul"
  if ! grep -q '^## Execution[[:space:]]*$' "$soul"; then
    [[ ! -s "$soul" ]] || printf '
' >> "$soul"
    cat >> "$soul" <<'SOUL_BLOCK'
## Execution
Use tools to perform actions rather than merely describing them. Verify important changes before reporting success, read back writes when appropriate, preserve literal IDs/paths exactly, and continue until the requested task is actually complete.
SOUL_BLOCK
  else
    echo "SOUL.md already has an Execution section; leaving it unchanged."
  fi
}

compile_check() {
  log "Compile-checking patched Python files"
  local paths=()
  local f
  for f in "${TOOL_FILES[@]}"; do
    paths+=("$HERMES_REPO/tools/$f")
  done
  "$PYTHON" -m py_compile "${paths[@]}"
}

verify() {
  preflight
  compile_check
  log "Hermes version"
  hermes --version || true
  log "Prompt-size breakdown"
  (cd "$HERMES_HOME" && HERMES_PLATFORM=cli hermes prompt-size)
  printf '
Runtime check: start a fresh Hermes session, send "hello", then run /context all.
'
}

rollback() {
  preflight
  local dir="${1:-$BACKUP_ROOT/latest}"
  [[ -e "$dir" ]] || die "Backup not found: $dir"
  dir=$(readlink -f "$dir")
  [[ -f "$dir/config.yaml" ]] || die "Invalid backup directory: $dir"

  log "Restoring $dir"
  cp "$dir/config.yaml" "$HERMES_HOME/config.yaml"
  if [[ -f "$dir/SOUL.was-absent" ]]; then
    rm -f "$HERMES_HOME/SOUL.md"
  elif [[ -f "$dir/SOUL.md" ]]; then
    cp "$dir/SOUL.md" "$HERMES_HOME/SOUL.md"
  fi
  local f
  for f in "${TOOL_FILES[@]}"; do
    cp "$dir/tools/$f" "$HERMES_REPO/tools/$f"
  done
  compile_check
  echo "Rollback complete."
}

apply_all() {
  preflight
  local version backup
  version=$(hermes --version 2>/dev/null | head -1 || true)
  echo "Detected: $version"
  if [[ "$version" != *"v0.20.4"* ]]; then
    echo "WARNING: this patch set was captured from Hermes Agent v0.20.4 (2026.8.18)."
    echo "The source patch compatibility check will abort before source edits if the files differ."
  fi

  backup=$(backup_files)
  echo "Backup: $backup"
  apply_tool_patches
  patch_config
  patch_soul
  compile_check
  log "Optimization complete"
  (cd "$HERMES_HOME" && HERMES_PLATFORM=cli hermes prompt-size)
  echo
  echo "Rollback command: $0 rollback '$backup'"
  echo "For the authoritative runtime count: start a fresh Hermes session, send hello, then run /context all."
}

usage() {
  cat <<EOF
Usage:
  $0 apply               Apply all context optimizations
  $0 verify              Compile-check and show prompt-size
  $0 rollback [BACKUP]   Restore a backup (defaults to latest)
EOF
}

case "${1:-apply}" in
  apply) apply_all ;;
  verify) verify ;;
  rollback) rollback "${2:-}" ;;
  -h|--help|help) usage ;;
  *) usage; exit 2 ;;
esac
