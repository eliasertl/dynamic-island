#!/usr/bin/env bash
# Format all C++ sources with the project .clang-format. Run before a commit.
set -euo pipefail
root="$(cd "$(dirname "$0")/.." && pwd)"
cd "$root"
clang-format -i \
    Cli/*.cpp \
    Src/core/include/island/core/*.hpp Src/core/src/*.cpp \
    Src/platform/include/island/platform/*.hpp Src/platform/win/src/*.cpp \
    Src/ui/include/island/ui/*.hpp Src/ui/src/*.cpp \
    Src/shell/include/island/shell/*.hpp Src/shell/src/*.cpp \
    Src/launcher/include/island/launcher/*.hpp Src/launcher/src/*.cpp \
    Src/components/include/island/components/*.hpp \
    Src/components/*/*.hpp Src/components/*/*.cpp \
    Src/app/*.cpp \
    Tests/unit/core/*.cpp Tests/unit/ui/*.cpp Tests/unit/platform/*.cpp \
    Tests/unit/shell/*.cpp Tests/unit/components/*.cpp Tests/unit/launcher/*.cpp
