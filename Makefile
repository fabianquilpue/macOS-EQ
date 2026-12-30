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
installer: eq
	./package.zsh
