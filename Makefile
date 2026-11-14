FPC = fpc -Mobjfpc -Fusrc -FUbuild
.PHONY: all test clean
all: build/mkbasic build/numtest build/bintest

build/mkbasic: src/*.pas src/*.inc src/mkbasic.lpr
	@mkdir -p build
	$(FPC) -obuild/mkbasic src/mkbasic.lpr

build/numtest: src/*.pas tests/numtest.pas
	@mkdir -p build
	$(FPC) -obuild/numtest tests/numtest.pas

build/bintest: src/*.pas tests/bintest.pas
	@mkdir -p build
	$(FPC) -obuild/bintest tests/bintest.pas

test: all
	./build/numtest
	./build/bintest
	./tools/difftest.sh

clean:
	rm -rf build
