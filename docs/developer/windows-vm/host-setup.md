# Windows VM: Linux host and SSH

For developers: step 1 of the Windows VM setup. Install the virtualization
packages on the Linux host, create the VM, and set up a VM-only SSH key. Next:
[Windows guest setup](guest-setup.md).

## Packages and VM

Install QEMU, libvirt, virt-manager, OpenSSH, Git, GNU tar and Bash.
On Arch:

~~~sh
sudo pacman -S --needed qemu-full libvirt virt-manager virt-viewer dnsmasq edk2-ovmf openssh git tar
~~~

Configure the relevant libvirt services for your installation. Create a
Windows 11 x64 virtual machine named ketupaview-win in virt-manager, with
OVMF/UEFI, TPM 2.0, virtio drivers, private NAT networking, and an SSD-backed
virtual disk. A suggested starting allocation is 4-8 vCPUs, 8-12 GiB of
RAM (when available), and 120+ GiB disk. Prefer a stable DHCP reservation.

~~~sh
virsh -c qemu:///system list --all
virsh -c qemu:///system start ketupaview-win
virsh -c qemu:///system domifaddr ketupaview-win --source lease
~~~

Ensure your Linux user can operate libvirt without invoking the helper as root.

## SSH access

Do this once the guest runs OpenSSH Server (see [guest setup](guest-setup.md)).

For host-triggered builds, create a **VM-only SSH key** on Arch. Never copy
your normal GitHub private key into the guest:

~~~sh
ssh-keygen -t ed25519 -f "$HOME/.ssh/ketupaview_vm" -C ketupaview-vm
~~~

Copy **only the .pub file** into Windows. If the Windows SSH account belongs
to Administrators (common with a fresh Windows 11 installation), Windows
OpenSSH expects keys in `C:\ProgramData\ssh\administrators_authorized_keys`
with ACLs limited to Administrators and SYSTEM. Standard users use
`%USERPROFILE%\.ssh\authorized_keys`. See Microsoft's OpenSSH
key-management guidance for the exact ACL commands. The private VM-only
key remains on Linux.
Example Linux ~/.ssh/config:

~~~sshconfig
Host kv-win
  HostName 192.168.122.100
  User kvdev
  IdentityFile ~/.ssh/ketupaview_vm
  IdentitiesOnly yes
  StrictHostKeyChecking yes
~~~

Replace the example IP and username. Verify the SSH host key before first
use. Check passwordless key authentication:

~~~sh
ssh -o BatchMode=yes kv-win 'echo READY'
~~~

The helper assumes the standard Windows OpenSSH cmd.exe login shell,
with the Windows user's home directory as the initial working directory,
and SCP supporting relative files in that home directory.

