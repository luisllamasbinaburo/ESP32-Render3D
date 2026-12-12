# Copyright 2026 Luis Llamas. SPDX-License-Identifier: Apache-2.0
# Requires CMake, a C++17 compiler and ImageMagick 7 on PATH.
$ErrorActionPreference = 'Stop'
$root = (Resolve-Path (Join-Path $PSScriptRoot '../..')).Path
$build = Join-Path $root 'build'
$frames = Join-Path $PSScriptRoot 'frames'
$images = Join-Path $root 'docs/images'
New-Item -ItemType Directory -Force $images | Out-Null
cmake -S $root -B $build
if ($LASTEXITCODE) { throw 'CMake configure failed' }
cmake --build $build --config Release
if ($LASTEXITCODE) { throw 'CMake build failed' }
$exe = Join-Path $build 'Release/render3d_sim.exe'
if (!(Test-Path $exe)) { $exe = Join-Path $build 'render3d_sim.exe' }
& $exe $frames
if ($LASTEXITCODE) { throw 'Simulation failed' }
$inputFrames = foreach ($name in @('sphere','torus','teapot')) {
    for ($i=0; $i -lt 40; $i++) { Join-Path $frames ('{0}-{1:D3}.ppm' -f $name,$i) }
}
magick -delay 5 -loop 0 @inputFrames -filter point -resize 300% -colors 128 -layers Optimize (Join-Path $images 'demo.gif')
if ($LASTEXITCODE) { throw 'GIF encoding failed' }
magick (Join-Path $frames 'sphere-005.ppm') (Join-Path $frames 'torus-005.ppm') (Join-Path $frames 'teapot-000.ppm') +append -filter point -resize 300% (Join-Path $images 'models.png')
if ($LASTEXITCODE) { throw 'PNG encoding failed' }
