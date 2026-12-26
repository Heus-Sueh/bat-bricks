# bat-bricks canonical build & verification gates (rea-research)

PYTHON ?= python3
GAME_DIR ?= $(or $(BAT_BRICKS_GAME_DIR),$(if $(wildcard orig),orig,$(if $(wildcard game_files),game_files,orig)))
ANDROID_NDK_HOME ?= $(shell ls -d $(HOME)/Android/Sdk/ndk/* 2>/dev/null | sort -Vr | head -n 1)

.PHONY: all verify audit gen build-dxvk-native build-linux32 build-linux64 build-android-native build-game-linux32 test-game-entry test-dat-oracle test-hlsl-compile-all test-linux32 test-linux64 check clean

all: check

verify:
	$(PYTHON) tools/verify_assets.py --manifest docs/binary-manifest.json --game-dir "$(GAME_DIR)"

audit:
	$(PYTHON) tools/link_bridge.py --audit --generate-prelude

gen: verify
	$(PYTHON) tools/link_bridge.py --generate --game-dir "$(GAME_DIR)" --out-dir build/generated

build-dxvk-native:
	$(PYTHON) tools/build_dxvk_native.py --arch all

build-linux32:
	cmake --preset linux-x86-release
	cmake --build --preset linux-x86-release

build-game-linux32: verify build-linux32
	$(PYTHON) tools/build_lb1_linux32.py --game-dir "$(GAME_DIR)"

test-game-entry: build-game-linux32
	./build/linux-x86-release/bat-bricks-game --game-dir "$(GAME_DIR)" --verify-entry

test-dat-oracle: build-linux64 build-game-linux32
	./build/linux-x86_64-release/bat_bricks_dat_oracle --game-dir "$(shell $(PYTHON) -c 'import pathlib; p=pathlib.Path("$(GAME_DIR)"); print(p if (p/"GAME.DAT").exists() else next(s for s in sorted(p.iterdir()) if s.is_dir() and (s/"GAME.DAT").exists()))')" --out build/generated/dat_oracle.oracle.json
	$(PYTHON) tests/differential/test_dat_oracle.py --all-files

test-hlsl-compile-all: build-dxvk-native build-linux64 build-game-linux32
	./build/linux-x86_64-release/bat_bricks_hlsl_oracle --exe "$(shell $(PYTHON) -c 'import pathlib; p=pathlib.Path("$(GAME_DIR)"); print((p/"LEGOBatman.exe") if (p/"LEGOBatman.exe").exists() else next(s/"LEGOBatman.exe" for s in sorted(p.iterdir()) if s.is_dir() and (s/"LEGOBatman.exe").exists()))')" --out build/generated/hlsl_compile.oracle.json
	$(PYTHON) tests/differential/test_hlsl_compile_all.py

build-linux64:
	cmake --preset linux-x86_64-release
	cmake --build --preset linux-x86_64-release

build-android-native:
	ANDROID_NDK_HOME="$(ANDROID_NDK_HOME)" cmake --preset android-arm64-release
	cmake --build --preset android-arm64-release

test-linux32: build-linux32
	ctest --preset linux-x86-release

test-linux64: build-linux64
	ctest --preset linux-x86_64-release

check: audit test-linux32 test-linux64 build-android-native
	$(PYTHON) tests/differential/test_oracle_manifest.py
	$(PYTHON) tests/differential/test_dat_oracle.py
	$(PYTHON) tests/differential/test_hlsl_compile_all.py
	$(PYTHON) tools/check_no_drift.py --sim-dir src --diff-test-dir tests/differential --queue docs/QUEUE.md

clean:
	rm -rf build/
