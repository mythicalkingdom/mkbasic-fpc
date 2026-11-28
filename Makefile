# SPDX-License-Identifier: GPL-3.0-or-later
FPC = fpc -Mobjfpc -Fusrc -Fu../mkhostreg-fpc/src -FUbuild
.PHONY: all test clean
all: build/mkbasic build/numtest build/bintest build/hosttest

build/mkbasic: src/*.pas src/*.inc src/mkbasic.lpr
	@mkdir -p build
	$(FPC) -obuild/mkbasic src/mkbasic.lpr

build/numtest: src/*.pas tests/numtest.pas
	@mkdir -p build
	$(FPC) -obuild/numtest tests/numtest.pas

build/bintest: src/*.pas tests/bintest.pas
	@mkdir -p build
	$(FPC) -obuild/bintest tests/bintest.pas

build/hosttest: src/*.pas src/*.inc tests/hosttest.pas ../mkhostreg-fpc/src/HostReg.pas
	@mkdir -p build
	$(FPC) -obuild/hosttest tests/hosttest.pas

test: all
	./build/hosttest
	./build/numtest
	./build/bintest
	./tools/difftest.sh

clean:
	rm -rf build
