# Copyright 2026 Luis Llamas. SPDX-License-Identifier: Apache-2.0
# Requires CMake, a C++17 compiler, FFmpeg and ImageMagick 7 on PATH.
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
foreach ($mode in @('--gallery','--pipeline')) {
    & $exe $frames $mode
    if ($LASTEXITCODE) { throw "Simulation failed for $mode" }
}

# Build one palette per loop to keep highlights stable from frame to frame.
function Export-RenderLoop([string]$name, [string[]]$scenes, [int]$width) {
    $sources = foreach ($scene in $scenes) {
        '-framerate'; '25'; '-i'; (Join-Path $frames "$scene-%03d.ppm")
    }
    $stack = if ($scenes.Count -gt 1) { "hstack=inputs=$($scenes.Count)," } else { '' }
    $filter = "${stack}scale=${width}:-1:flags=lanczos,split[a][b];[a]palettegen[p];[b][p]paletteuse=dither=none"
    ffmpeg -v error -y @sources -filter_complex $filter -frames:v 120 -loop 0 (Join-Path $images "$name.gif")
    if ($LASTEXITCODE) { throw "GIF encoding failed for $name" }
}
Export-RenderLoop demo @('knot','teapot','torus') 864
Export-RenderLoop spacecraft @('spacecraft') 512
Export-RenderLoop pipeline @('pipeline') 320
Export-RenderLoop metal @('metal2') 448
Export-RenderLoop orbit @('orbit') 448

function Export-RenderStrip([string]$name, [string[]]$files) {
    $paths = foreach ($file in $files) { Join-Path $frames "$file.ppm" }
    magick @paths +append -resize 960x (Join-Path $images "$name.png")
    if ($LASTEXITCODE) { throw "PNG encoding failed for $name" }
}
Export-RenderStrip materials @('metal0-000','metal1-000','metal2-000')
Export-RenderStrip models @('knot-002','teapot-000','torus-005','sphere-000')
Export-RenderStrip pipeline @('pipeline-000','pipeline-030','pipeline-060')
