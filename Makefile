CXX=clang++
FLAGS=-std=c++17 -O3 -Wall -Wextra -arch x86_64 -mmacosx-version-min=13.0 -fobjc-arc -Wno-deprecated-declarations
LIBS=-framework Foundation -framework CoreAudio -framework CoreMIDI -framework Accelerate -framework Security -framework IOKit
eq: main.mm Info.plist *.hpp
	$(CXX) $(FLAGS) main.mm -Wl,-sectcreate,__TEXT,__info_plist,Info.plist $(LIBS) -o eq.next
	mv -f eq.next eq
tests: tests.mm *.hpp
	$(CXX) $(FLAGS) tests.mm $(LIBS) -o tests
check: tests
	./tests

.PHONY: installer check
installer: eq Login.tar.gz
	./package.zsh

Login.tar.gz: Login.m Login.plist
	@set -eu; work=$$(mktemp -d); trap 'rm -rf "$$work"' EXIT; \
	app="$$work/macOS EQ Login.app"; mkdir -p "$$app/Contents/MacOS"; \
	cp Login.plist "$$app/Contents/Info.plist"; \
	clang -arch x86_64 -mmacosx-version-min=13.0 -fobjc-arc -Wall -O2 Login.m \
	  -framework Foundation -framework ServiceManagement -o "$$app/Contents/MacOS/EQLogin"; \
	codesign -s - "$$app"; codesign --verify --strict "$$app"; \
	COPYFILE_DISABLE=1 tar -czf "$$work/login.tar.gz" -C "$$work" "macOS EQ Login.app"; \
	mv "$$work/login.tar.gz" "$@"
