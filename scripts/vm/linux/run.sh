#!/usr/bin/env bash
# Windows VM development: worktree snapshot -> SCP -> native MSVC build/CTest.
set -euo pipefail
usage() {
  cat <<'HELP'
Usage: bash scripts/vm/linux/run.sh [--build-only|--test-only|--sync-only|--gui|--run]
          [--release] [--jobs N] [--filter TEST_NAME] [--shutdown]
Environment: KV_VM_SSH (required, Windows SSH alias), KV_VM_NAME (default
ketupaview-win), KV_VM_URI (default qemu:///system).
HELP
}
mode=all
preset=windows-debug
jobs=4
filter=
shutdown=0
while (($#)); do
  case "$1" in
    --build-only) mode=build ;;
    --test-only) mode=test ;;
    --sync-only) mode=sync ;;
    --gui) mode=gui ;;
    --run) mode=run ;;
    --release) preset=windows-release ;;
    --jobs)
      shift
      (($#)) && [[ "$1" =~ ^[1-9][0-9]*$ ]] || { echo 'Invalid --jobs' >&2; exit 2; }
      jobs=$1 ;;
    --filter)
      shift
      (($#)) && [[ "$1" =~ ^[A-Za-z0-9_.-]+$ ]] || { echo 'Filter must be a simple test name, with letters/digits/._-' >&2; exit 2; }
      filter=$1 ;;
    --shutdown) shutdown=1 ;;
    -h|--help) usage; exit 0 ;;
    *) echo "Unknown argument: $1" >&2; usage >&2; exit 2 ;;
  esac
  shift
done

if [[ "$mode" == run && "$shutdown" -eq 1 ]]; then
  echo '--run and --shutdown cannot be combined: Windows must stay running to display the app.' >&2
  exit 2
fi
vm_name=${KV_VM_NAME:-ketupaview-win}
vm_uri=${KV_VM_URI:-qemu:///system}
ssh_target=${KV_VM_SSH:-}
[[ -n "$ssh_target" ]] || { echo 'Set KV_VM_SSH (e.g. kv-win)' >&2; exit 2; }
[[ "$vm_name" =~ ^[A-Za-z0-9_.-]+$ && "$ssh_target" =~ ^[A-Za-z0-9_.@-]+$ ]] || { echo 'Unsafe VM or SSH name' >&2; exit 2; }
for tool in virsh ssh scp git tar mktemp; do command -v "$tool" >/dev/null || { echo "Missing $tool" >&2; exit 2; }; done
repo=$(git rev-parse --show-toplevel)
cd "$repo"
runid="kv$(date -u +%Y%m%d%H%M%S)_${BASHPID}"
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
guest_script=kv-vm-invoke-$runid.ps1
guest_worker=kv-vm-worker-$runid.ps1
guest_archive=kv-vm-source-$runid.tar

state=$(virsh -c "$vm_uri" domstate "$vm_name" | tr -d '\r')
if [[ "$state" != running ]]; then
  [[ "$state" == 'shut off' ]] || { echo "Unsupported VM state: $state" >&2; exit 1; }
  virsh -c "$vm_uri" start "$vm_name"
fi
echo "Waiting for Windows SSH: $ssh_target"
connected=0
for ((i=0;i<90;i++)); do
  if ssh -o BatchMode=yes -o ConnectTimeout=3 "$ssh_target" 'echo READY' >/dev/null 2>&1; then connected=1; break; fi
  sleep 3
done
((connected)) || { echo 'Windows SSH unreachable: check address, keys and firewall' >&2; exit 1; }

remote() {
  local args="powershell.exe -NoProfile -NonInteractive -ExecutionPolicy Bypass -File $guest_script -Action $1 -RunId $runid -Preset $preset -Jobs $jobs"
  if [[ -n "$filter" ]]; then args="$args -Filter $filter"; fi
  ssh -o BatchMode=yes "$ssh_target" "$args"
}
sync_source() {
  echo 'Creating tar snapshot: tracked and nonignored untracked files...'
  # Skip tracked files deleted in this working tree; /MIR removes them in the guest.
  : > "$work/files"
  while IFS= read -r -d '' file; do
    if [[ -e "$file" || -L "$file" ]]; then printf '%s\0' "$file" >> "$work/files"; fi
  done < <(git ls-files -co --exclude-standard -z)
  tar -cf "$work/source.tar" --null -T "$work/files"
  scp -q "$work/source.tar" "$ssh_target:$guest_archive"
  scp -q "$repo/scripts/vm/windows/invoke.ps1" "$ssh_target:$guest_script"
  scp -q "$repo/scripts/vm/windows/gui-worker.ps1" "$ssh_target:$guest_worker"
  remote Sync
}
if [[ "$mode" == test ]]; then
  scp -q "$repo/scripts/vm/windows/invoke.ps1" "$ssh_target:$guest_script"
else
  sync_source
fi
case "$mode" in
 sync) ;;
 build) remote Build ;;
 test) remote Test ;;
 all) remote Build; remote Test ;;
 run)
  # Fail early rather than attempting to relink a running Windows executable.
  remote CheckAppStopped
  remote Build
  remote StartApp
  ;;
 gui)
  remote Build
  remote StartGui
  echo 'Waiting for interactive Windows test result...'
  completed=0
  for ((i=0;i<720;i++)); do
    set +e
    remote GuiStatus
    code=$?
    set -e
    if ((code == 3)); then sleep 5; continue; fi
    completed=1
    ((code == 0)) || { echo "Windows GUI CTest failed ($code)" >&2; exit "$code"; }
    break
  done
  ((completed)) || { echo 'GUI tests timed out, inspect guest reports' >&2; exit 1; }
  ;;
esac
echo "Windows VM $mode completed successfully ($preset)"
if ((shutdown)); then virsh -c "$vm_uri" shutdown "$vm_name"; fi

