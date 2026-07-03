#pragma once

namespace xyzedit::constants {

// --- View ---
inline constexpr double kDefaultZoom = 40.0;
inline constexpr double kZoomMin = 10.0;
inline constexpr double kZoomMax = 300.0;
inline constexpr double kPanStep = 15.0;
inline constexpr double kRotationStep = 0.087;  // ~5 degrees in radians
inline constexpr double kAutoZoomMarginFactor = 0.4;
inline constexpr double kScrollZoomIn = 1.05;
inline constexpr double kScrollZoomOut = 0.95;
inline constexpr double kMouseRotateScale = 0.01;

// --- Atom rendering ---
inline constexpr double kAtomScaleH = 0.12;       // hydrogen screen radius scale
inline constexpr double kAtomScaleHeavy = 0.15;    // heavy atom screen radius scale
inline constexpr double kPickAtomScale = 0.2;       // larger radius for click picking
inline constexpr double kMinAtomRadius = 2.0;       // minimum rendered atom radius (px)
inline constexpr double kMinPickRadius = 5.0;        // minimum picking radius (px)

// --- Fog ---
inline constexpr double kFogNear = 1.0;   // Å of depth before fog starts
inline constexpr double kMaxFog  = 0.70;  // opacity cap on the deepest atoms

// --- Font ---
// font_scale (3/4 keys) multiplies the zoom-derived label size. The clamp maxima
// are generous so the user's scaling stays visible even when zoomed in (otherwise
// the size saturates at the max and the keys appear to do nothing).
inline constexpr double kFontScaleMin = 0.4;
inline constexpr double kFontScaleMax = 4.0;
inline constexpr double kFontScaleStep = 0.15;
inline constexpr double kAtomLabelZoomScale = 0.25;
inline constexpr int kAtomLabelSizeMin = 6;
inline constexpr int kAtomLabelSizeMax = 64;
inline constexpr double kBondLabelZoomScale = 0.2;
inline constexpr int kBondLabelSizeMin = 5;
inline constexpr int kBondLabelSizeMax = 52;
inline constexpr double kBondLabelOffsetScale = 0.6;

// --- Geometry nudge ---
inline constexpr double kDistNudge = 0.05;   // Angstroms per +/- press
inline constexpr double kAngleNudge = 5.0;    // degrees per +/- press
inline constexpr double kAngleClampMin = 0.5;
inline constexpr double kAngleClampMax = 179.5;
inline constexpr double kMinDist = 0.3;

// --- Fragment merge ---
inline constexpr double kBondLengthScale = 0.75;   // scale VDW bond threshold to get bond length
inline constexpr double kBondLengthMin = 0.9;
inline constexpr double kBondLengthMax = 2.5;

// --- Fragment view ---
inline constexpr double kFragAutoZoomMargin = 0.35;

}  // namespace xyzedit::constants
