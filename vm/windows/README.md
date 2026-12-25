# Lab VM on Windows (VirtualBox)

The Linux setup (`./setup`, `vm/reset`) builds the lab VM `bud` with Lima on QEMU/KVM. This guide
builds the same VM on a Windows laptop with VirtualBox: same Ubuntu build, same size, same
provisioning scripts. The Linux setup is the reference. Each step here is its Windows equivalent,
added to this guide only after it worked on a real Windows machine.

> **Status: complete.** Steps 1–13 are done and checked: the VM boots, you can log in over SSH,
> the course is cloned to `/course`, it's provisioned and passes `vm/verify`, `tools/lab` runs
> experiments in it, and a `clean` snapshot gives you a working reset.

## Why not just run `./setup` inside a Linux VM?

`./setup` needs KVM. On a Windows machine that runs Hyper-V (or Windows security features that
use it, as many company laptops do), VirtualBox itself runs on top of Hyper-V and cannot offer
nested virtualization. So there is no KVM inside a VirtualBox VM, and Lima cannot start `bud`
there. Instead, the VirtualBox VM **is** `bud`.

| What the Linux setup does | Windows equivalent |
|---|---|
| Checks for KVM, installs QEMU and Lima | VirtualBox 7.1 or later, driven with `VBoxManage` |
| `bud.yaml` `images:` pins the `.img` cloud image | The `.vmdk` of the same Ubuntu release, checked against Ubuntu's SHA256 |
| `disk: 20GiB` | Convert the image to VDI and resize it to 20 GB |
| Lima builds a cloud-init disk for you | You write `user-data` and `meta-data` and package them as a `CIDATA` ISO |
| `limactl shell bud` | `ssh` with a dedicated key |
| The repo is mounted at `/course` | The repo is cloned inside the VM (a Windows checkout has CRLF line endings, which break the scripts) |

## Host prerequisites

- Windows 10/11 x86_64, about 25 GB free disk space, 8 GB of RAM or more.
- [VirtualBox](https://www.virtualbox.org/wiki/Downloads) 7.1 or later (tested with 7.2.24).
- Node 22.23.4 or later and Python 3.11 or later, for the course site and the checks. Without admin
  rights, [mise](https://mise.jdx.dev/) can install both for this repo only. Run this in the
  repo folder:

  ```powershell
  mise use --env local node@22 python@3.12   # writes mise.local.toml; other folders keep their versions
  ```

All commands below are for **PowerShell**. Make a short name for VirtualBox's command-line tool
first. It lasts until you close the window (to keep it, add the same line to the file at `$PROFILE`):

```powershell
Set-Alias vbm "C:\Program Files\Oracle\VirtualBox\VBoxManage.exe"
```

## Step 1: Create an SSH key for the lab

This key replaces what `limactl shell` does for you: it lets you log in to the VM without a
password. The private key (`bud_ed25519`) never leaves your computer. The public key
(`bud_ed25519.pub`) goes into the VM in a later step.

```powershell
ssh-keygen -t ed25519 -f $HOME\.ssh\bud_ed25519 -C "bud-lab"
```

`ssh-keygen` asks for a passphrase. One is recommended. An empty one is acceptable for a
throwaway VM that only your computer can reach.

## Step 2: Download the pinned Ubuntu disk and verify it

This is the same build that `vm/bud.yaml` pins (Ubuntu 26.04 LTS, `release-20261016`), published
as a VMDK, a disk format VirtualBox can read.

```powershell
New-Item -ItemType Directory -Force "$HOME\VirtualBox VMs\bud" | Out-Null
cd "$HOME\VirtualBox VMs\bud"
curl.exe -fL -o ubuntu-26.04-cloudimg.vmdk https://cloud-images.ubuntu.com/releases/resolute/release-20261016/ubuntu-26.04-server-cloudimg-amd64.vmdk
(Get-FileHash ubuntu-26.04-cloudimg.vmdk -Algorithm SHA256).Hash
```

The hash must be
`F4A98BDF37EB9938FD2A70C7FAD11FC067D0507B50D1E7E6C2D595B2B73DDE6D`
(Ubuntu's published value from that release's `SHA256SUMS`). If it differs, delete the file and download it again.

**Don't** run `vbm showmediuminfo` on this file yet. Ubuntu's VMDK has an all-zero UUID. Inspecting
it adds it to VirtualBox's disk list under a made-up UUID, and the conversion in Step 3 then fails
with *"UUID … does not match the value … stored in the media registry"*.

## Step 3: Convert the disk to VDI and grow it to 20 GB

The download is a *streamOptimized* VMDK: compressed for downloading, slow to run from, and
impossible to resize. Convert it to VirtualBox's own format (VDI), then grow it from 10 GB to the
20 GB in `bud.yaml`. The new disk is sparse: it only takes up the space the VM actually writes.

```powershell
vbm clonemedium disk ubuntu-26.04-cloudimg.vmdk bud.vdi --format VDI
vbm modifymedium disk bud.vdi --resize 20480
```

`clonemedium` adds the source `.vmdk` to VirtualBox's disk list as a side effect, where it shows as
`inaccessible` (for the same UUID reason as above). Remove that entry. This doesn't delete the
file, which you can keep as a verified backup.

```powershell
vbm list hdds                       # find the UUID of the ubuntu-26.04-cloudimg.vmdk entry
vbm closemedium disk <that-UUID>
```

Check the result:

```powershell
vbm showmediuminfo disk bud.vdi
```

Expect `Storage format: VDI`, `Format variant: dynamic default` and `Capacity: 20480 MBytes`.
`Size on disk` is about 2.2 GB, larger than the download because the data is no longer compressed.

If a previous attempt already left an `inaccessible` `.vmdk` entry, `clonemedium` fails until you
remove it with `vbm closemedium disk <UUID>` as above.

## Step 4: Write the cloud-init files

The cloud image has no users and no passwords. On first boot, cloud-init inside Ubuntu looks for a
disk labelled `CIDATA` and follows the three files on it. Lima writes these for you. Here you write
them yourself, in a `seed` folder:

```powershell
New-Item -ItemType Directory -Force "$HOME\VirtualBox VMs\bud\seed" | Out-Null
cd "$HOME\VirtualBox VMs\bud\seed"
```

The files must have **Linux line endings (LF) and no file extension**. Each command below writes
its text with LF endings. Notepad adds `.txt` to new files and saves Windows line endings (CRLF),
so avoid it here, or fix the file afterwards as shown under *Troubleshooting*.

**`user-data`**: your account and SSH key. Print your public key with
`Get-Content $HOME\.ssh\bud_ed25519.pub` and paste that single line in place of the placeholder.
Choose any lowercase user name; this guide uses `bud_user`.

```powershell
$cfg = @'
#cloud-config
hostname: bud
users:
  - name: bud_user
    groups: [sudo]
    shell: /bin/bash
    sudo: "ALL=(ALL) NOPASSWD:ALL"
    lock_passwd: true
    ssh_authorized_keys:
      - PASTE THE ONE LINE FROM bud_ed25519.pub HERE
ssh_pwauth: false
'@
($cfg -replace "`r", "") + "`n" | Set-Content user-data -NoNewline
```

`#cloud-config` must be the first line, or cloud-init ignores the file without an error. The
account has no password (`lock_passwd: true`), so the SSH key is the only way in, and `sudo` needs
no password. Lima sets up its user the same way.

**`meta-data`**: the machine's identity. cloud-init runs its one-time setup once per
`instance-id`. To make it run again on an existing disk, change the ID (for example to `bud-02`).

```powershell
"instance-id: bud-01`nlocal-hostname: bud`n" | Set-Content meta-data -NoNewline
```

**`network-config`**: by default cloud-init sets up only the first network adapter. This file sets
up both: adapter 1 (NAT, for the internet) by DHCP, and adapter 2 (host-only, for SSH from Windows)
at the fixed address `192.168.56.10`. That address is outside VirtualBox's DHCP range
(`.101`–`.254`). Each adapter is matched by its MAC address, which Step 6 gives the VM. Keep the
MACs in quotes, because YAML can read unquoted `08:00:27` as a number. Adapter 2 has no gateway, so
internet traffic always uses adapter 1.

```powershell
$cfg = @'
network:
  version: 2
  ethernets:
    nat:
      match:
        macaddress: "08:00:27:b0:d0:01"
      dhcp4: true
    hostonly:
      match:
        macaddress: "08:00:27:b0:d0:02"
      addresses: [192.168.56.10/24]
'@
($cfg -replace "`r", "") + "`n" | Set-Content network-config -NoNewline
```

Check that your host-only network is `192.168.56.1/24` before you rely on this address. Run
`vbm list hostonlyifs` and look at `IPAddress`. If yours differs, use an address from your network instead.

## Step 5: Package the files as the `CIDATA` ISO

cloud-init reads the files from a read-only CD image with the volume label `CIDATA`. Plain ISO 9660
allows only short uppercase names, so the image also needs Rock Ridge (the names Linux reads) and
Joliet (the names Windows reads) to keep `user-data` and the others intact. Windows has no built-in
tool for this. The Python library [pycdlib](https://github.com/clalancette/pycdlib) does it.

Install pycdlib from the repo folder, where mise provides Python 3.12:

```powershell
cd "<path to bottom-up-docker>"
python -m pip install pycdlib
```

Build the ISO from the `bud` folder. That folder is outside the repo, so `mise exec` selects the
Python. In PowerShell the `--` must be quoted (`'--'`): `mise activate` makes `mise` a PowerShell
function, and PowerShell removes a bare `--` before a function sees it.

```powershell
cd "$HOME\VirtualBox VMs\bud"
@'
import pycdlib
iso = pycdlib.PyCdlib()
iso.new(interchange_level=3, joliet=3, rock_ridge="1.09", vol_ident="CIDATA")
for name in ["user-data", "meta-data", "network-config"]:
    iso.add_file("seed/" + name,
                 iso_path="/" + name.upper().replace("-", "_") + ".;1",  # ISO 9660 name
                 rr_name=name,                                           # Rock Ridge (Linux) name
                 joliet_path="/" + name)                                 # Joliet (Windows) name
iso.write("seed.iso")
iso.close()
print("seed.iso written")
'@ | mise exec python@3.12 '--' python -
```

Expect `seed.iso written`. The ISO is about 68 KB.

## Step 6: Create the VM

This step does what `bud.yaml` describes: 4 CPUs, 3 GB of RAM, the disk from Step 3, and the seed
ISO as a CD. It also adds two virtio network cards with the MAC addresses from `network-config`,
and a serial port that writes the console to `console.log`. With no screen, that file is how you
see the boot.

```powershell
cd "$HOME\VirtualBox VMs\bud"
vbm createvm --name bud --ostype Ubuntu_64 --register
vbm modifyvm bud --cpus 4 --memory 3072 --ioapic on --rtc-use-utc on --audio-enabled off
vbm modifyvm bud --nic1 nat --nictype1 virtio --macaddress1 080027B0D001
vbm modifyvm bud --nic2 hostonly --nictype2 virtio --macaddress2 080027B0D002 --host-only-adapter2 "VirtualBox Host-Only Ethernet Adapter"
vbm modifyvm bud --uart1 0x3F8 4 --uart-mode1 file "$HOME\VirtualBox VMs\bud\console.log"
vbm storagectl bud --name SATA --add sata --controller IntelAhci --portcount 2
vbm storageattach bud --storagectl SATA --port 0 --device 0 --type hdd --medium bud.vdi
vbm storageattach bud --storagectl SATA --port 1 --device 0 --type dvddrive --medium seed.iso
```

`--ioapic on` is required for more than one CPU. Type the `--host-only-adapter2` line as **one
line**. A line break inside the quotes becomes part of the adapter name, and the VM then can't
connect to the adapter. Check the settings with:

```powershell
vbm showvminfo bud --machinereadable | Select-String '^(cpus|memory|nic[12]|macaddress[12]|hostonlyadapter2|uartmode1|"SATA-[01]-0")='
```

Don't use the VirtualBox app's *New VM* wizard for this. Its *ISO Image* field is for an **installer**
ISO. The cloud image already has Ubuntu installed, and `seed.iso` holds only settings, not an OS.

## Step 7: First boot and first SSH login

```powershell
vbm startvm bud --type headless
Get-Content console.log -Wait -Tail 40      # Ctrl+C stops watching, not the VM
```

Within 1–3 minutes, expect these lines:

- `Linux version 7.0.0-38-generic`: the cloud image already has the kernel that `vm/verify` pins.
- `Datasource DataSourceNoCloud [seed=/dev/sr0]`: cloud-init found the `CIDATA` CD.
- `Authorized keys from /home/bud_user/.ssh/authorized_keys`: your key was installed.
- A `BEGIN SSH HOST KEY FINGERPRINTS` block. Note the `(ED25519)` line.
- `bud login:` at the end.

Then log in from Windows:

```powershell
ssh -i $HOME\.ssh\bud_ed25519 bud_user@192.168.56.10
```

On the first connection, `ssh` shows the VM's ED25519 fingerprint. Type `yes` only if it matches
the one in `console.log`. You should get a `bud_user@bud:~$` prompt.

The network table in `console.log` may show a DHCP address such as `192.168.56.101` on `enp0s8`.
That's a short-lived address from early boot. Check the live state inside the VM with
`ip -br addr`, which should show `192.168.56.10/24` on `enp0s8`.

## Step 8: Check the kernel and clone the course into `/course`

On Linux, Lima mounts the repo into the VM at `/course`. Here the repo is cloned inside the VM
instead, owned by your user so you can edit and pull without `sudo`. Inside the VM:

```bash
uname -r                                     # expect 7.0.0-38-generic (the pinned kernel)
sudo mkdir /course                           # only root can create folders at the top level
sudo chown bud_user:bud_user /course         # make it yours
git clone https://github.com/ns-ekow/bottom-up-docker /course   # no sudo: clone as bud_user
file /course/setup /course/vm/provision.sh   # expect "ASCII text executable", no "CRLF"
git -C /course log -1 --oneline              # the latest commit; matches origin/main
git -C /course status --short                # no output: a clean copy
```

Clone into `/course`, not `~/course`: the course scripts expect the top-level path. Don't use
`sudo git clone`. It leaves every file owned by root, and git then refuses to work there.

## Step 9: Provision the VM

This runs the same `vm/provision.sh` that `vm/reset` runs on Linux, unchanged. It holds the kernel
packages, installs the apt packages, downloads Go, Docker, containerd, runc, BuildKit and buildx
(each checked against `vm/versions.env`), builds delve, sets up the systemd units, and adds you to
the `docker` group. It's safe to run again if it stops partway. Inside the VM:

```bash
sudo bash /course/vm/provision.sh 2>&1 | tee ~/provision.log
tail -n 15 ~/provision.log                          # last line: ==> done; run /course/vm/verify …
grep -nE '^==>|CHECKSUM|E: |rror' ~/provision.log   # every step heading, and no errors
```

It takes several minutes. `==> delve` prints only `go: downloading …` lines and then nothing
while it compiles. While it runs, don't press Ctrl+Z (it pauses the program) or Ctrl+C (it stops
it) in that window.

## Step 10: Verify

Log out and back in, so the new `docker` group membership takes effect. Then, inside the VM:

```bash
bash /course/vm/verify; echo "exit code: $?"
docker run --rm hello-world                         # works without sudo
```

Expect an `ok` line for go, dockerd, docker, containerd, runc, buildkitd, buildx, dlv and kernel
`7.0.0-38-generic`. The engine line should show `driver=overlayfs cgroup=systemd/v2`, the facts
should show `cgroup fs: cgroup2fs` and `Ubuntu 26.04.1 LTS`, and the exit code should be `0`. New
logins start in `/course`.

## Step 11: Take a clean snapshot (the equivalent of `vm/reset`)

On Linux, `vm/reset` deletes the VM and builds it again. Here a VirtualBox snapshot does the same
job in seconds. Take it with the VM powered off, so it holds only the disk and not 3 GB of memory.

```bash
sudo poweroff                                       # inside the VM; the SSH session drops
```

```powershell
vbm showvminfo bud --machinereadable | Select-String '^VMState='   # wait for VMState="poweroff"
vbm snapshot bud take clean --description "Provisioned, vm/verify passed, kernel 7.0.0-38-generic"
vbm snapshot bud list                               # Name: clean … *
```

From now on, VirtualBox writes every change to a differencing disk on top of `clean`. Restoring
`clean` throws those changes away.

## Step 12: Day-to-day commands

| What | Linux (Lima) | Windows (PowerShell) |
|---|---|---|
| Start | `limactl start bud` | `vbm startvm bud --type headless` (wait about a minute before `ssh`) |
| Log in | `limactl shell bud` | `ssh -i $HOME\.ssh\bud_ed25519 bud_user@192.168.56.10` |
| Stop | `limactl stop bud` | `vbm controlvm bud acpipowerbutton` (a clean shutdown) |
| State | `limactl list` | `vbm showvminfo bud --machinereadable \| Select-String '^VMState='` |
| Reset | `vm/reset` | Stop, wait for `VMState="poweroff"`, then `vbm snapshot bud restorecurrent` |

Reset one step at a time. `acpipowerbutton` returns at once, while Ubuntu takes several seconds
to shut down, and `restorecurrent` is refused while the VM is still running:

```powershell
vbm controlvm bud acpipowerbutton
vbm showvminfo bud --machinereadable | Select-String '^VMState='   # repeat until "poweroff"
vbm snapshot bud restorecurrent                                     # prints 0%...100%
vbm startvm bud --type headless
```

To check that a reset really happened, write a file under `/var/lib/bud` before it. It's gone
afterwards. On Windows, the old differencing disk in `Snapshots\` is replaced by a new one.

## Step 13: Run experiments with `tools/lab`

`tools/lab` recognizes a Lima VM by a socket file that Lima creates. This VM has no such file, so
set `BUD_IN_VM=1` to tell the script it's already inside the lab VM. Files in `/etc/profile.d/`
run at every login, which makes the setting permanent. Inside the VM:

```bash
echo 'export BUD_IN_VM=1' | sudo tee /etc/profile.d/bud-in-vm.sh
exit                                                # log in again so the file is read
```

After logging in again:

```bash
echo "BUD_IN_VM=$BUD_IN_VM"                         # expect BUD_IN_VM=1
cd /course
tools/lab exp m00/pid-namespace; echo "exit code: $?"
```

Expect `inside: pid=1`, a line starting with `ok    exp`, and `exit code: 0`.

Some tests build the pinned upstream source, which `./setup` downloads on Linux. Download it inside
the VM (about 730 MB; it's safe to run again if it's interrupted):

```bash
tools/fetch-src                                     # one "ok" line per project
```

Then replace the `clean` snapshot, or the next reset removes the setting and the source. Shut the VM down with
`sudo poweroff`, wait for `VMState="poweroff"`, and run in PowerShell:

```powershell
vbm snapshot bud delete clean                       # removes the restore point, keeps the current disk
vbm snapshot bud take clean --description "Provisioned, vm/verify passed, tools/lab works (BUD_IN_VM=1)"
vbm snapshot bud list                               # one snapshot: clean … *
```

Don't run `restorecurrent` before this: it goes back to the old snapshot and discards both.

## Troubleshooting

| Symptom | Cause and fix |
|---|---|
| `clonemedium` fails: *UUID … does not match the value … stored in the media registry* | A stale `.vmdk` entry is in VirtualBox's disk list. Run `vbm list hdds` to find it, then `vbm closemedium disk <UUID>`. See Step 3. |
| A seed file is named `user-data.txt`, or has CRLF line endings | Notepad did this. Rewrite it with LF endings and the right name: `((Get-Content user-data.txt) -join "`n") + "`n" \| Set-Content user-data -NoNewline`, then delete the `.txt`. |
| `Python was not found` outside the repo | mise pins Python only inside the repo folder. Use `mise exec python@3.12 '--' python …` |
| `mise exec`: *required arguments were not provided: [-- COMMAND]* | PowerShell removed a bare `--`. Quote it: `'--'`. |
| `ssh` times out | Check that you're using `192.168.56.10`, not an address from the boot log. Test with `Test-NetConnection 192.168.56.10 -Port 22`. |
| `ping 192.168.56.1` from inside the VM fails | That's normal: Windows' firewall blocks incoming ping. Only Windows → VM traffic matters. |
| git in `/course`: *detected dubious ownership in repository* | The clone is owned by root (it was run with `sudo`). Make it yours: `sudo chown -R bud_user:bud_user /course`. Don't add a `safe.directory` exception, which only hides the problem. |
| `provision.sh` seems stuck, and `ps -o pid,stat,cmd -p <PID>` shows `T` for `apt-get` (or another step) | The process is paused, usually by Ctrl+Z in its window. From a second SSH session, resume it with `sudo kill -CONT <PID>`. Nothing is lost. |
| `ssh` times out after a start, and `console.log` ends in `Kernel panic - not syncing` (seen once: `BUG: ENTRY_TRAMPOLINE stack guard page was hit` in `snapd`) | An occasional guest crash when VirtualBox runs on Hyper-V (`HM: … fall back to NEM` in `Logs\VBox.log`). The OS has stopped, so the power button does nothing. Run `vbm controlvm bud poweroff`, then `vbm startvm bud --type headless`. If it happens again, try fewer CPUs: with the VM off, run `vbm modifyvm bud --cpus 2`. |
| `tools/lab` inside the VM: *VM 'bud' is not running* | `BUD_IN_VM` isn't set, so the script thinks it's on the host. See Step 13, and log in again after creating the file. If it's set, update the repo: `git -C /course pull --ff-only`. |
| `shim-subreaper` fails: *cannot stat '../../src/containerd/.'* | The pinned source isn't in the VM. Run `tools/fetch-src` (Step 13). |
| After a reset, files from before it are still there | `restorecurrent` didn't run, or was refused because the VM was still shutting down. Wait for `VMState="poweroff"`, then run it again and look for `0%...100%`. |
| You need a way in while the host-only network is broken | Add a temporary NAT port forward: `vbm controlvm bud natpf1 "ssh,tcp,127.0.0.1,2222,,22"`, then run `ssh -i $HOME\.ssh\bud_ed25519 -p 2222 bud_user@127.0.0.1`. Remove it afterwards with `vbm controlvm bud natpf1 delete ssh`. |
