# Windows VM: security and troubleshooting

For developers: how to keep the VM safe, and where to look when SSH,
configure, build or tests fail. Common fixes for agents are also in the
[Windows VM skill](../../../.agents/skills/ketupaview-windows-vm/SKILL.md).

## Security

Use a disposable/snapshotted VM, verified SSH host keys, restricted private
network access and a dedicated build account. Do not run untrusted code.

## Where to look

| Failure | Check |
| --- | --- |
| Connection | SSH authorization, sshd firewall, Windows VM network and the current user's directory |
| Configure | Visual Studio, matching Qt 6.12 Image Formats, vcpkg manifest and CMake logs |
| CTest | The guest build tree under `Testing/Temporary/LastTest.log` |
| GUI tests | The reports folder |
| App does not appear after `--run` | See [launch](usage.md#launch-ketupaview-in-the-windows-desktop) |
| `Failed to locate XML data for Qt version '6.12.0'` | See [guest setup](guest-setup.md#recommended-standalone-automated-bootstrap) |

The build cache is never inside the synced source directory.

## Validation status

- **Verified** (December 2026, Windows 11 guest): `run.sh --build-only`
  and `run.sh --test-only`, with the full CTest suite and with `--filter`.
- **Not verified end to end:** provisioning a new guest with the bootstrap
  and setup scripts, and the interactive GUI tests. Check them on your guest
  before relying on them.
- The VM is a development aid, not a release gate: release packages are
  built and tested by CI ([releasing](../releasing.md)).
