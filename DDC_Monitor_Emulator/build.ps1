param(
    [string]$Toolchain = ''
)

$ErrorActionPreference = 'Stop'
$proj = $PSScriptRoot
if (-not $Toolchain) {
    $candidates = @(
        'D:\CHCHCH\MounRiver_Studio3\MRSResources\components\WCH\Toolchain\RISC-V Embedded GCC15\bin',
        'D:\CHCHCH\MounRiver_Studio3\resources\app\resources\win32\components\WCH\Toolchain\RISC-V Embedded GCC\bin'
    )
    foreach ($candidate in $candidates) {
        $newGcc = Join-Path $candidate 'riscv32-wch-elf-gcc.exe'
        $oldGcc = Join-Path $candidate 'riscv-none-embed-gcc.exe'
        if ((Test-Path -LiteralPath $newGcc) -or (Test-Path -LiteralPath $oldGcc)) {
            $Toolchain = $candidate
            break
        }
    }
}
if (-not $Toolchain) {
    throw 'RISC-V GCC toolchain not found. Pass -Toolchain <bin directory>.'
}
if (Test-Path -LiteralPath (Join-Path $Toolchain 'riscv32-wch-elf-gcc.exe')) {
    $prefix = 'riscv32-wch-elf-'
} elseif (Test-Path -LiteralPath (Join-Path $Toolchain 'riscv-none-embed-gcc.exe')) {
    $prefix = 'riscv-none-embed-'
} else {
    throw "No supported RISC-V GCC prefix found in: $Toolchain"
}
$gcc = Join-Path $Toolchain ($prefix + 'gcc.exe')
$objcopy = Join-Path $Toolchain ($prefix + 'objcopy.exe')
$size = Join-Path $Toolchain ($prefix + 'size.exe')

$out = Join-Path $proj 'build_cli'
if (Test-Path -LiteralPath $out) {
    Remove-Item -LiteralPath $out -Recurse -Force
}
New-Item -ItemType Directory -Path $out | Out-Null

$includes = @('Core', 'Debug', 'User', 'Peripheral/inc', 'Startup') |
    ForEach-Object { '-I' + (Join-Path $proj $_) }

$cflags = @(
    '-march=rv32imac', '-mabi=ilp32', '-msmall-data-limit=8', '-mno-save-restore',
    '-Os', '-fmessage-length=0', '-fsigned-char', '-ffunction-sections',
    '-fdata-sections', '-Wunused', '-Wuninitialized', '-Wall', '-Wextra',
    '-Wno-unused-parameter', '-fno-common', '-g', '-std=gnu99'
)

$sources = @()
$sources += Get-ChildItem -LiteralPath (Join-Path $proj 'Peripheral/src') -Filter '*.c'
$sources += Get-ChildItem -LiteralPath (Join-Path $proj 'User') -Filter '*.c'
$sources += Get-Item -LiteralPath (Join-Path $proj 'Core/core_riscv.c')
$sources += Get-Item -LiteralPath (Join-Path $proj 'Debug/debug.c')
$sources += Get-Item -LiteralPath (Join-Path $proj 'Startup/startup_ch32v20x_D6.S')

$objects = @()
foreach ($src in $sources) {
    $obj = Join-Path $out ($src.BaseName + '.o')
    & $gcc @cflags @includes -c $src.FullName -o $obj
    if ($LASTEXITCODE -ne 0) {
        exit $LASTEXITCODE
    }
    $objects += $obj
}

$elf = Join-Path $out 'DDC_Monitor_Emulator.elf'
$hex = Join-Path $out 'DDC_Monitor_Emulator.hex'
$bin = Join-Path $out 'DDC_Monitor_Emulator.bin'
$map = Join-Path $out 'DDC_Monitor_Emulator.map'

$linkFlags = @(
    '-march=rv32imac', '-mabi=ilp32',
    '-T', (Join-Path $proj 'Ld/Link.ld'),
    '-nostartfiles', '-Wl,--gc-sections',
    '--specs=nano.specs', '--specs=nosys.specs',
    '-o', $elf
)
& $gcc @linkFlags @objects '-lc' '-lm' "-Wl,-Map=$map"
if ($LASTEXITCODE -ne 0) {
    exit $LASTEXITCODE
}
& $objcopy -O ihex $elf $hex
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
& $objcopy -O binary $elf $bin
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
& $size $elf
