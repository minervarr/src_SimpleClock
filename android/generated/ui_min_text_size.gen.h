#pragma once

// A stand-in for the header app_shell's build can GENERATE
// (app_shell/cmake/AppShellMinTextSize.cmake measures the thinnest stroke of the
// faces an app ships and derives the smallest legible size from it).
//
// That generator is a host tool and cannot run under the NDK cross-compiler, and
// this repo's desktop build deliberately builds only core/ (ROADMAP M0.2), so there
// is no desktop tree to copy the generated header from. The value is therefore
// stated rather than measured: 18 px, the same order as Matrix Player's measured
// 18.29 px for the same New Computer Modern family (ADR-008).
constexpr float kMinReadableTextSizePx = 18.0f;
