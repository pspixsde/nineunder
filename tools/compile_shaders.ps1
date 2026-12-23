# Compile Nine Under Slang shaders to SPIR-V (same outputs as shaders/CMakeLists.txt).
# Normally the CMake build does this; use the script when building outside CMake.

$ErrorActionPreference = "Stop"
$Shaders = Join-Path $PSScriptRoot "..\shaders"
Set-Location $Shaders

$slangc = (Get-Command slangc -ErrorAction SilentlyContinue).Source
if (-not $slangc -and $env:VULKAN_SDK) {
    $candidate = Join-Path $env:VULKAN_SDK "Bin\slangc.exe"
    if (Test-Path $candidate) { $slangc = $candidate }
}
if (-not $slangc) {
    Write-Error "slangc not found. Install the Vulkan SDK (1.4.363+) or Slang."
    exit 1
}
Write-Host "Using slangc: $slangc"

$targets = @(
    @("mesh.slang", "vertex",   "vertexMain",       "mesh.vert.spv"),
    @("mesh.slang", "fragment", "fragmentMain",     "mesh.frag.spv"),
    @("mesh.slang", "vertex",   "shadowVertexMain", "shadow.vert.spv"),
    @("mesh.slang", "vertex",   "skinnedVertexMain", "skinned.vert.spv"),
    @("mesh.slang", "vertex",   "skinnedShadowVertexMain", "skinned_shadow.vert.spv"),
    @("mesh.slang", "vertex",   "depthVertexMain", "depth.vert.spv"),
    @("mesh.slang", "vertex",   "skinnedDepthVertexMain", "skinned_depth.vert.spv"),
    @("vale.slang", "vertex",   "valeVertexMain",   "vale.vert.spv"),
    @("vale.slang", "fragment", "valeFragmentMain", "vale.frag.spv"),
    @("post.slang", "vertex",   "fullscreenMain",   "post.vert.spv"),
    @("post.slang", "fragment", "downsampleMain",   "bloom_down.frag.spv"),
    @("post.slang", "fragment", "upsampleMain",     "bloom_up.frag.spv"),
    @("post.slang", "fragment", "compositeMain",    "composite.frag.spv"),
    @("post.slang", "fragment", "aoMain",           "ao.frag.spv"),
    @("post.slang", "fragment", "aoBlurMain",       "ao_blur.frag.spv")
)
foreach ($t in $targets) {
    $flags = if ($t[1] -eq "vertex") { @("-fp-mode", "precise") } else { @() } # see shaders/CMakeLists.txt
    & $slangc $t[0] @flags -matrix-layout-column-major -target spirv -stage $t[1] -entry $t[2] -o $t[3]
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
}

Write-Host "Shaders compiled to shaders/*.spv"
