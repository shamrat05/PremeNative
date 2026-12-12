# Create the four-corner app icon using Win32's 32-bit ICO bitmap format.
param([string]$Output)
$sizes = 16,32,48,64
$writer = [IO.BinaryWriter]::new([IO.File]::Create($Output))
try {
    $writer.Write([uint16]0)
    $writer.Write([uint16]1)
    $writer.Write([uint16]$sizes.Count)
    $offset = 6+16*$sizes.Count
    foreach ($n in $sizes) {
        $length = 40+4*$n*$n+4*[Math]::Ceiling($n/32)*$n
        $writer.Write([byte]$n)
        $writer.Write([byte]$n)
        $writer.Write([uint16]0)
        $writer.Write([uint16]1)
        $writer.Write([uint16]32)
        $writer.Write([int]$length)
        $writer.Write([int]$offset)
        $offset += $length
    }
    foreach ($n in $sizes) {
        foreach ($v in @(40,$n,($n*2),2097153,0,($n*$n*4),0,0,0,0)) {$writer.Write([int]$v)}
        for ($y=0;$y -lt $n;$y++) {
            for ($x=0;$x -lt $n;$x++) {
                $a=([Math]::Min($x,$n-1-$x)+0.5)*16/$n
                $b=([Math]::Min($y,$n-1-$y)+0.5)*16/$n
                $pixel=0xff171f2b
                if ($a -lt 4 -and $b -lt 4 -and (($a-4)*($a-4)+($b-4)*($b-4)) -gt 16){$pixel=0}
                if ($a -ge 3 -and $b -ge 3 -and $a -lt 7 -and $b -lt 7 -and ($a -lt 5 -or $b -lt 5)){
                    $pixel=if($x -lt $n/2){0xff7ce6c1}else{0xff91bcff}
                }
                $writer.Write([int]$pixel)
            }
        }
        $writer.Write([byte[]]::new((4*[Math]::Ceiling($n/32)*$n)))
    }
} finally {$writer.Dispose()}
