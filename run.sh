#!/usr/bin/bash

clear
rm -f a.out
g++ -Wall -Wextra -O2 -std=c++23 *.cpp

echo COMPILED
./a.out && { echo "a.out did not crash, running VALGRIND"; valgrind --error-exitcode=123 --leak-check=full --show-leak-kinds=all --errors-for-leak-kinds=all --run-cxx-freeres=yes -q a.out; }
