package main

// Minimal QR Code encoder (ISO/IEC 18004), standard library only, for the
// 2FA enrollment otpauth URI: byte mode, error-correction level M,
// versions 1-10. Returns the module matrix (true = dark) without quiet
// zone; the dashboard renders it as SVG rects.

import "fmt"

type qrSpec struct {
	totalCodewords int
	ecPerBlock     int
	groups         [][2]int // {block count, data codewords per block}
	alignment      []int
	remainderBits  int
}

// Level-M parameters for versions 1..10.
var qrSpecsM = []qrSpec{
	{26, 10, [][2]int{{1, 16}}, nil, 0},
	{44, 16, [][2]int{{1, 28}}, []int{6, 18}, 7},
	{70, 26, [][2]int{{1, 44}}, []int{6, 22}, 7},
	{100, 18, [][2]int{{2, 32}}, []int{6, 26}, 7},
	{134, 24, [][2]int{{2, 43}}, []int{6, 30}, 7},
	{172, 16, [][2]int{{4, 27}}, []int{6, 34}, 7},
	{196, 18, [][2]int{{4, 31}}, []int{6, 22, 38}, 0},
	{242, 22, [][2]int{{2, 38}, {2, 39}}, []int{6, 24, 42}, 0},
	{292, 22, [][2]int{{3, 36}, {2, 37}}, []int{6, 26, 46}, 0},
	{346, 26, [][2]int{{4, 43}, {1, 44}}, []int{6, 28, 50}, 0},
}

func (s qrSpec) dataCodewords() int {
	n := 0
	for _, g := range s.groups {
		n += g[0] * g[1]
	}
	return n
}

func (s qrSpec) blockCount() int {
	n := 0
	for _, g := range s.groups {
		n += g[0]
	}
	return n
}

// --- GF(256) arithmetic, primitive polynomial x^8+x^4+x^3+x^2+1 ---

var gfExp [512]byte
var gfLog [256]byte

func init() {
	x := 1
	for i := 0; i < 255; i++ {
		gfExp[i] = byte(x)
		gfLog[byte(x)] = byte(i)
		x <<= 1
		if x&0x100 != 0 {
			x ^= 0x11d
		}
	}
	for i := 255; i < 512; i++ {
		gfExp[i] = gfExp[i-255]
	}
}

func gfMul(a, b byte) byte {
	if a == 0 || b == 0 {
		return 0
	}
	return gfExp[int(gfLog[a])+int(gfLog[b])]
}

// rsDivisor returns the Reed-Solomon generator polynomial coefficients.
func rsDivisor(degree int) []byte {
	result := make([]byte, degree)
	result[degree-1] = 1
	root := byte(1)
	for i := 0; i < degree; i++ {
		for j := range result {
			result[j] = gfMul(result[j], root)
			if j+1 < len(result) {
				result[j] ^= result[j+1]
			}
		}
		root = gfMul(root, 0x02)
	}
	return result
}

func rsRemainder(data, divisor []byte) []byte {
	result := make([]byte, len(divisor))
	for _, b := range data {
		factor := b ^ result[0]
		copy(result, result[1:])
		result[len(result)-1] = 0
		for i := range result {
			result[i] ^= gfMul(divisor[i], factor)
		}
	}
	return result
}

// --- bit stream ---

type bitBuffer struct{ bits []bool }

func (b *bitBuffer) appendBits(value uint32, length int) {
	for i := length - 1; i >= 0; i-- {
		b.bits = append(b.bits, (value>>uint(i))&1 == 1)
	}
}

func (b *bitBuffer) bytes() []byte {
	out := make([]byte, len(b.bits)/8)
	for i, bit := range b.bits {
		if bit {
			out[i/8] |= 1 << uint(7-i%8)
		}
	}
	return out
}

// qrEncode encodes text as a QR matrix at EC level M.
func qrEncode(text string) ([][]bool, error) {
	data := []byte(text)
	version := 0
	var spec qrSpec
	for v := 1; v <= len(qrSpecsM); v++ {
		s := qrSpecsM[v-1]
		lengthBits := 8
		if v >= 10 {
			lengthBits = 16
		}
		if 4+lengthBits+len(data)*8 <= s.dataCodewords()*8 {
			version, spec = v, s
			break
		}
	}
	if version == 0 {
		return nil, fmt.Errorf("qr: data too long (%d bytes)", len(data))
	}

	// Data bit stream: byte mode, length, payload, terminator, padding.
	var bb bitBuffer
	bb.appendBits(0x4, 4)
	if version >= 10 {
		bb.appendBits(uint32(len(data)), 16)
	} else {
		bb.appendBits(uint32(len(data)), 8)
	}
	for _, c := range data {
		bb.appendBits(uint32(c), 8)
	}
	capacity := spec.dataCodewords() * 8
	terminator := capacity - len(bb.bits)
	if terminator > 4 {
		terminator = 4
	}
	bb.appendBits(0, terminator)
	for len(bb.bits)%8 != 0 {
		bb.appendBits(0, 1)
	}
	for pad := byte(0xec); len(bb.bits) < capacity; pad ^= 0xec ^ 0x11 {
		bb.appendBits(uint32(pad), 8)
	}
	dataBytes := bb.bytes()

	// Split into blocks, compute EC, interleave.
	divisor := rsDivisor(spec.ecPerBlock)
	var blocks [][]byte
	var ecBlocks [][]byte
	offset := 0
	for _, g := range spec.groups {
		for i := 0; i < g[0]; i++ {
			block := dataBytes[offset : offset+g[1]]
			offset += g[1]
			blocks = append(blocks, block)
			ecBlocks = append(ecBlocks, rsRemainder(block, divisor))
		}
	}
	var final bitBuffer
	maxData := 0
	for _, b := range blocks {
		if len(b) > maxData {
			maxData = len(b)
		}
	}
	for i := 0; i < maxData; i++ {
		for _, b := range blocks {
			if i < len(b) {
				final.appendBits(uint32(b[i]), 8)
			}
		}
	}
	for i := 0; i < spec.ecPerBlock; i++ {
		for _, b := range ecBlocks {
			final.appendBits(uint32(b[i]), 8)
		}
	}
	final.appendBits(0, spec.remainderBits)

	// Draw matrix, try all masks, keep the lowest-penalty result.
	size := version*4 + 17
	bestScore := -1
	var best [][]bool
	for mask := 0; mask < 8; mask++ {
		m := drawQRMatrix(version, spec, size, final.bits, mask)
		score := qrPenalty(m)
		if bestScore < 0 || score < bestScore {
			bestScore, best = score, m
		}
	}
	return best, nil
}

func drawQRMatrix(version int, spec qrSpec, size int, dataBits []bool, mask int) [][]bool {
	modules := make([][]bool, size)
	isFunc := make([][]bool, size)
	for i := range modules {
		modules[i] = make([]bool, size)
		isFunc[i] = make([]bool, size)
	}
	set := func(x, y int, dark bool) {
		if x >= 0 && x < size && y >= 0 && y < size {
			modules[y][x] = dark
			isFunc[y][x] = true
		}
	}

	// Timing patterns.
	for i := 0; i < size; i++ {
		set(6, i, i%2 == 0)
		set(i, 6, i%2 == 0)
	}
	// Finder patterns with separators.
	drawFinder := func(cx, cy int) {
		for dy := -4; dy <= 4; dy++ {
			for dx := -4; dx <= 4; dx++ {
				dist := dx
				if dy > dist {
					dist = dy
				}
				if -dx > dist {
					dist = -dx
				}
				if -dy > dist {
					dist = -dy
				}
				set(cx+dx, cy+dy, dist != 2 && dist != 4)
			}
		}
	}
	drawFinder(3, 3)
	drawFinder(size-4, 3)
	drawFinder(3, size-4)

	// Alignment patterns.
	for _, ay := range spec.alignment {
		for _, ax := range spec.alignment {
			// Skip overlaps with finder patterns.
			if (ax == spec.alignment[0] && ay == spec.alignment[0]) ||
				(ax == spec.alignment[0] && ay == spec.alignment[len(spec.alignment)-1]) ||
				(ax == spec.alignment[len(spec.alignment)-1] && ay == spec.alignment[0]) {
				continue
			}
			for dy := -2; dy <= 2; dy++ {
				for dx := -2; dx <= 2; dx++ {
					dist := dx
					if dy > dist {
						dist = dy
					}
					if -dx > dist {
						dist = -dx
					}
					if -dy > dist {
						dist = -dy
					}
					set(ax+dx, ay+dy, dist != 1)
				}
			}
		}
	}

	// Reserve format information areas (filled after masking).
	for i := 0; i < 6; i++ {
		set(8, i, true)
	}
	set(8, 7, true)
	set(8, 8, true)
	set(7, 8, true)
	for i := 9; i < 15; i++ {
		set(14-i, 8, true)
	}
	for i := 0; i < 8; i++ {
		set(size-1-i, 8, true)
	}
	for i := 8; i < 15; i++ {
		set(8, size-15+i, true)
	}
	set(8, size-8, true) // dark module

	// Version information areas (versions >= 7).
	if version >= 7 {
		for i := 0; i < 18; i++ {
			set(size-11+i%3, i/3, false)
			set(i/3, size-11+i%3, false)
		}
	}

	// Place data bits in zigzag, applying the mask to data modules only.
	i := 0
	for right := size - 1; right >= 1; right -= 2 {
		if right == 6 {
			right = 5
		}
		for vert := 0; vert < size; vert++ {
			for j := 0; j < 2; j++ {
				x := right - j
				upward := (right+1)&2 == 0
				y := vert
				if upward {
					y = size - 1 - vert
				}
				if !isFunc[y][x] && i < len(dataBits) {
					bit := dataBits[i]
					if qrMaskBit(mask, x, y) {
						bit = !bit
					}
					modules[y][x] = bit
					i++
				}
			}
		}
	}

	// Format information: EC level M indicator = 00.
	drawFormatBits(modules, size, mask)
	if version >= 7 {
		drawVersionBits(modules, size, version)
	}
	return modules
}

func qrMaskBit(mask, x, y int) bool {
	switch mask {
	case 0:
		return (x+y)%2 == 0
	case 1:
		return y%2 == 0
	case 2:
		return x%3 == 0
	case 3:
		return (x+y)%3 == 0
	case 4:
		return (x/3+y/2)%2 == 0
	case 5:
		return (x*y)%2+(x*y)%3 == 0
	case 6:
		return ((x*y)%2+(x*y)%3)%2 == 0
	default:
		return ((x+y)%2+(x*y)%3)%2 == 0
	}
}

func drawFormatBits(m [][]bool, size, mask int) {
	data := mask // EC level M = 0b00 in the top two bits
	rem := data
	for i := 0; i < 10; i++ {
		rem = (rem << 1) ^ ((rem >> 9) * 0x537)
	}
	bits := ((data << 10) | (rem & 0x3ff)) ^ 0x5412
	get := func(i int) bool { return (bits>>uint(i))&1 == 1 }
	// First copy.
	for i := 0; i < 6; i++ {
		m[i][8] = get(i)
	}
	m[7][8] = get(6)
	m[8][8] = get(7)
	m[8][7] = get(8)
	for i := 9; i < 15; i++ {
		m[8][14-i] = get(i)
	}
	// Second copy.
	for i := 0; i < 8; i++ {
		m[8][size-1-i] = get(i)
	}
	for i := 8; i < 15; i++ {
		m[size-15+i][8] = get(i)
	}
	m[size-8][8] = true // dark module
}

func drawVersionBits(m [][]bool, size, version int) {
	rem := version
	for i := 0; i < 12; i++ {
		rem = (rem << 1) ^ ((rem >> 11) * 0x1f25)
	}
	bits := (version << 12) | (rem & 0xfff)
	for i := 0; i < 18; i++ {
		bit := (bits>>uint(i))&1 == 1
		m[i/3][size-11+i%3] = bit
		m[size-11+i%3][i/3] = bit
	}
}

// qrPenalty implements the four ISO mask-evaluation rules.
func qrPenalty(m [][]bool) int {
	size := len(m)
	score := 0
	// Rule 1: runs of >=5 same-color modules in rows/columns.
	runPenalty := func(get func(i int) bool) int {
		s, runColor, runLen := 0, get(0), 1
		for i := 1; i < size; i++ {
			if get(i) == runColor {
				runLen++
			} else {
				if runLen >= 5 {
					s += 3 + runLen - 5
				}
				runColor, runLen = get(i), 1
			}
		}
		if runLen >= 5 {
			s += 3 + runLen - 5
		}
		return s
	}
	for y := 0; y < size; y++ {
		yy := y
		score += runPenalty(func(i int) bool { return m[yy][i] })
		score += runPenalty(func(i int) bool { return m[i][yy] })
	}
	// Rule 2: 2x2 blocks of the same color.
	for y := 0; y < size-1; y++ {
		for x := 0; x < size-1; x++ {
			if m[y][x] == m[y][x+1] && m[y][x] == m[y+1][x] && m[y][x] == m[y+1][x+1] {
				score += 3
			}
		}
	}
	// Rule 3: finder-like patterns.
	pattern1 := []bool{true, false, true, true, true, false, true, false, false, false, false}
	pattern2 := []bool{false, false, false, false, true, false, true, true, true, false, true}
	matchAt := func(get func(i int) bool, start int, pat []bool) bool {
		for i, p := range pat {
			if get(start+i) != p {
				return false
			}
		}
		return true
	}
	for y := 0; y < size; y++ {
		for x := 0; x+11 <= size; x++ {
			if matchAt(func(i int) bool { return m[y][i] }, x, pattern1) ||
				matchAt(func(i int) bool { return m[y][i] }, x, pattern2) {
				score += 40
			}
			if matchAt(func(i int) bool { return m[i][y] }, x, pattern1) ||
				matchAt(func(i int) bool { return m[i][y] }, x, pattern2) {
				score += 40
			}
		}
	}
	// Rule 4: dark-module proportion.
	dark := 0
	for y := 0; y < size; y++ {
		for x := 0; x < size; x++ {
			if m[y][x] {
				dark++
			}
		}
	}
	total := size * size
	// Number of 5% steps away from 50%.
	num := dark*20 - total*10
	if num < 0 {
		num = -num
	}
	k := (num+total-1)/total - 1
	if k < 0 {
		k = 0
	}
	score += k * 10
	return score
}

// qrMatrixRows renders a matrix as rows of '1'/'0' for JSON transport.
func qrMatrixRows(m [][]bool) []string {
	rows := make([]string, len(m))
	for y, row := range m {
		b := make([]byte, len(row))
		for x, dark := range row {
			if dark {
				b[x] = '1'
			} else {
				b[x] = '0'
			}
		}
		rows[y] = string(b)
	}
	return rows
}
