probes:
	timeout 300 build/final/hardware-check/probes/gd14/x86_64-linux-gnu >build/analysis/logs/probe-runs/gd14.host 2>build/analysis/logs/probe-runs/gd14.host.stderr
	cmp build/analysis/logs/probe-runs/gd14.want build/analysis/logs/probe-runs/gd14.host
	timeout 300 build/final/hardware-check/probes/gd16/x86_64-linux-gnu >build/analysis/logs/probe-runs/gd16.host 2>build/analysis/logs/probe-runs/gd16.host.stderr
	cmp build/analysis/logs/probe-runs/gd16.want build/analysis/logs/probe-runs/gd16.host
	timeout 300 build/final/hardware-check/probes/gd18/x86_64-linux-gnu >build/analysis/logs/probe-runs/gd18.host 2>build/analysis/logs/probe-runs/gd18.host.stderr
	cmp build/analysis/logs/probe-runs/gd18.want build/analysis/logs/probe-runs/gd18.host
	timeout 300 build/final/hardware-check/probes/returned/x86_64-linux-gnu >build/analysis/logs/probe-runs/returned.host 2>build/analysis/logs/probe-runs/returned.host.stderr
	cmp build/analysis/logs/probe-runs/returned.want build/analysis/logs/probe-runs/returned.host
	timeout 300 build/final/hardware-check/probes/gd19/x86_64-linux-gnu >build/analysis/logs/probe-runs/gd19.host 2>build/analysis/logs/probe-runs/gd19.host.stderr
	cmp build/analysis/logs/probe-runs/gd19.want build/analysis/logs/probe-runs/gd19.host
	timeout 300 build/final/hardware-check/probes/gd19_return/x86_64-linux-gnu >build/analysis/logs/probe-runs/gd19_return.host 2>build/analysis/logs/probe-runs/gd19_return.host.stderr
	cmp build/analysis/logs/probe-runs/gd19_return.want build/analysis/logs/probe-runs/gd19_return.host
	timeout 300 build/final/hardware-check/probes/gd19_outer/x86_64-linux-gnu >build/analysis/logs/probe-runs/gd19_outer.host 2>build/analysis/logs/probe-runs/gd19_outer.host.stderr
	cmp build/analysis/logs/probe-runs/gd19_outer.want build/analysis/logs/probe-runs/gd19_outer.host
	timeout 300 qemu-aarch64 build/final/hardware-check/probes/gd14/aarch64-linux-gnu >build/analysis/logs/probe-runs/gd14.arm 2>build/analysis/logs/probe-runs/gd14.arm.stderr
	cmp build/analysis/logs/probe-runs/gd14.want build/analysis/logs/probe-runs/gd14.arm
	timeout 300 qemu-aarch64 build/final/hardware-check/probes/gd16/aarch64-linux-gnu >build/analysis/logs/probe-runs/gd16.arm 2>build/analysis/logs/probe-runs/gd16.arm.stderr
	cmp build/analysis/logs/probe-runs/gd16.want build/analysis/logs/probe-runs/gd16.arm
	timeout 300 qemu-aarch64 build/final/hardware-check/probes/gd18/aarch64-linux-gnu >build/analysis/logs/probe-runs/gd18.arm 2>build/analysis/logs/probe-runs/gd18.arm.stderr
	cmp build/analysis/logs/probe-runs/gd18.want build/analysis/logs/probe-runs/gd18.arm
	timeout 300 qemu-aarch64 build/final/hardware-check/probes/returned/aarch64-linux-gnu >build/analysis/logs/probe-runs/returned.arm 2>build/analysis/logs/probe-runs/returned.arm.stderr
	cmp build/analysis/logs/probe-runs/returned.want build/analysis/logs/probe-runs/returned.arm
	timeout 300 qemu-aarch64 build/final/hardware-check/probes/gd19/aarch64-linux-gnu >build/analysis/logs/probe-runs/gd19.arm 2>build/analysis/logs/probe-runs/gd19.arm.stderr
	cmp build/analysis/logs/probe-runs/gd19.want build/analysis/logs/probe-runs/gd19.arm
	timeout 300 qemu-aarch64 build/final/hardware-check/probes/gd19_return/aarch64-linux-gnu >build/analysis/logs/probe-runs/gd19_return.arm 2>build/analysis/logs/probe-runs/gd19_return.arm.stderr
	cmp build/analysis/logs/probe-runs/gd19_return.want build/analysis/logs/probe-runs/gd19_return.arm
	timeout 300 qemu-aarch64 build/final/hardware-check/probes/gd19_outer/aarch64-linux-gnu >build/analysis/logs/probe-runs/gd19_outer.arm 2>build/analysis/logs/probe-runs/gd19_outer.arm.stderr
	cmp build/analysis/logs/probe-runs/gd19_outer.want build/analysis/logs/probe-runs/gd19_outer.arm
	WINEDEBUG=-all WINEPREFIX=$(abspath build/wine-probes) timeout 300 /usr/bin/wine build/final/hardware-check/probes/gd14/*.exe >build/analysis/logs/probe-runs/gd14.wine 2>build/analysis/logs/probe-runs/gd14.wine.stderr
	cmp build/analysis/logs/probe-runs/gd14.want build/analysis/logs/probe-runs/gd14.wine
	WINEDEBUG=-all WINEPREFIX=$(abspath build/wine-probes) timeout 300 /usr/bin/wine build/final/hardware-check/probes/gd16/*.exe >build/analysis/logs/probe-runs/gd16.wine 2>build/analysis/logs/probe-runs/gd16.wine.stderr
	cmp build/analysis/logs/probe-runs/gd16.want build/analysis/logs/probe-runs/gd16.wine
	WINEDEBUG=-all WINEPREFIX=$(abspath build/wine-probes) timeout 300 /usr/bin/wine build/final/hardware-check/probes/gd18/*.exe >build/analysis/logs/probe-runs/gd18.wine 2>build/analysis/logs/probe-runs/gd18.wine.stderr
	cmp build/analysis/logs/probe-runs/gd18.want build/analysis/logs/probe-runs/gd18.wine
	WINEDEBUG=-all WINEPREFIX=$(abspath build/wine-probes) timeout 300 /usr/bin/wine build/final/hardware-check/probes/returned/*.exe >build/analysis/logs/probe-runs/returned.wine 2>build/analysis/logs/probe-runs/returned.wine.stderr
	cmp build/analysis/logs/probe-runs/returned.want build/analysis/logs/probe-runs/returned.wine
	WINEDEBUG=-all WINEPREFIX=$(abspath build/wine-probes) timeout 300 /usr/bin/wine build/final/hardware-check/probes/gd19/*.exe >build/analysis/logs/probe-runs/gd19.wine 2>build/analysis/logs/probe-runs/gd19.wine.stderr
	cmp build/analysis/logs/probe-runs/gd19.want build/analysis/logs/probe-runs/gd19.wine
	WINEDEBUG=-all WINEPREFIX=$(abspath build/wine-probes) timeout 300 /usr/bin/wine build/final/hardware-check/probes/gd19_return/*.exe >build/analysis/logs/probe-runs/gd19_return.wine 2>build/analysis/logs/probe-runs/gd19_return.wine.stderr
	cmp build/analysis/logs/probe-runs/gd19_return.want build/analysis/logs/probe-runs/gd19_return.wine
	WINEDEBUG=-all WINEPREFIX=$(abspath build/wine-probes) timeout 300 /usr/bin/wine build/final/hardware-check/probes/gd19_outer/*.exe >build/analysis/logs/probe-runs/gd19_outer.wine 2>build/analysis/logs/probe-runs/gd19_outer.wine.stderr
	cmp build/analysis/logs/probe-runs/gd19_outer.want build/analysis/logs/probe-runs/gd19_outer.wine
