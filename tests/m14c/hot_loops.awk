function fail(message) {
    print "FAIL [M14c] " isa ": " message > "/dev/stderr"
    failed = 1
}

function hex(text,    i, value) {
    sub(/^0x/, "", text)
    for (i = 1; i <= length(text); ++i)
        value = 16 * value + index("0123456789abcdef", substr(text, i, 1)) - 1
    return value
}

function destination(args,    fields) {
    split(args, fields)
    return fields[1] ~ /^0x[0-9a-f]+$/ ? hex(fields[1]) : -1
}

function is_gain(i) {
    if (isa == "sse2") return op[i] == "mulps" && operand[i] ~ /%xmm/
    if (isa == "avx2") return op[i] == "vmulps" && operand[i] ~ /%ymm/
    return (op[i] == "fmul" && operand[i] ~ /\.4s/) || op[i] == "fmul.4s"
}

function is_dot(i) {
    if (isa == "sse2") return op[i] == "pmuludq" && operand[i] ~ /%xmm/
    if (isa == "avx2") return op[i] == "vpmuldq" && operand[i] ~ /%ymm/
    return op[i] ~ /^smlal(\.|$)/
}

function branch(i) {
    return op[i] ~ /^(j|call|ret|b\.|bl|cb|tb)/ || op[i] == "b" || op[i] == "br"
}

function check_vector_exit(last,    i, clean) {
    for (i = last + 1; i <= count && i <= last + 20; ++i) {
        if (op[i] == "vzeroupper") clean = 1
        else if (operand[i] ~ /%ymm/) clean = 0
        else if (branch(i)) {
            if (!clean) fail("dirty upper lanes at vector exit: " line[i])
            return
        }
    }
    fail("missing vector exit after " line[last])
}

function check_loop(first, last, tag, gain,    i, loads, stores, code, memory) {
    for (i = first; i <= last; ++i) {
        memory = operand[i] ~ /[[(]/
        if (operand[i] ~ /\(%r(bp|sp)[,)]|\[(sp|x29)[,\]]/ ||
            op[i] ~ /^(ud2|brk|int3)$/ || (i < last && branch(i))) {
            fail("inner-loop stack access, trap, or intermediate branch: " line[i])
        }
        if (memory && isa ~ /^neon/ && (operand[i] ~ /^q[0-9]+, / || (!gain && operand[i] ~ /^d[0-9]+, /))) {
            if (op[i] == "ldr") ++loads
            else if (op[i] == "str") ++stores
            else fail("unexpected NEON memory operation: " line[i])
        } else if (memory && isa !~ /^neon/ && (op[i] ~ /^v?mov(ups|dqu)$/ ||
                   (!gain && op[i] ~ /^(movq|vpmovsxwd)$/))) {
            if (isa == "avx2" ? operand[i] !~ /%ymm/ : operand[i] !~ /%xmm/)
                fail("unexpected vector register width: " line[i])
            if (operand[i] ~ /^%/) ++stores
            else ++loads
        } else if (memory) {
            fail("unexpected inner-loop memory operation: " line[i])
        }
        code = code bytes[i]
    }
    if (loads != 1 || stores != gain) fail(tag " must have one data load and " gain " stores")
    print tag "\t" code > body_file
    printf "%s %s 0x%x-0x%x (%d instructions, loads=%d, stores=%d)\n",
           isa, tag, pc[first], pc[last], last - first + 1, loads, stores
    for (i = first; i <= last; ++i) print line[i]
    if (isa == "avx2") check_vector_exit(last)
}

function enqueue(i, dirty,    key) {
    if (i < fn_first || i >= fn_end) {
        fail("control-flow edge leaves " fn_name)
        return
    }
    key = i SUBSEP dirty
    if (key in visited) return
    visited[key] = 1
    queue[++tail] = i
    states[tail] = dirty
}

function check_ymm_function(name, low, high,    i, head, dirty, calls, returns, target) {
    fn_name = name
    fn_first = at[low]
    fn_end = fn_first
    if (!fn_first) {
        fail("no instructions at start of " name)
        return
    }
    while (fn_end <= count && pc[fn_end] < high) ++fn_end
    tail = 0
    # Require explicit cleanup even if this execution bypasses the vector loop.
    enqueue(fn_first, 1)
    for (head = 1; head <= tail; ++head) {
        i = queue[head]
        dirty = states[head]
        if (op[i] == "vzeroupper") dirty = 0
        else if (operand[i] ~ /%ymm/) dirty = 1

        if (op[i] ~ /^ret/) {
            ++returns
            if (dirty) fail("dirty upper lanes at return: " line[i])
            continue
        }
        if (op[i] ~ /^call/) {
            ++calls
            if (dirty) fail("dirty upper lanes at call: " line[i])
            dirty = 1
        }
        if (op[i] == "ud2") continue
        if (op[i] ~ /^j/) {
            target = destination(operand[i])
            enqueue(at[target], dirty)
            if (op[i] ~ /^jmp/) continue
        }
        enqueue(i + 1, dirty)
    }
    if (returns == 0) fail("no checked return in " name)
    printf "%s %s: %d call sites and %d returns checked for clean upper lanes\n", isa, name, calls, returns
}

/^[[:space:]]*[0-9a-f]+:/ {
    line_address = $0
    sub(/:.*/, "", line_address)
    sub(/^[[:space:]]+/, "", line_address)
    address = hex(line_address)
    instruction = $0
    sub(/^[^:]+:[[:space:]]+/, "", instruction)
    n = split(instruction, parts)
    code = ""
    for (j = 1; j <= n && parts[j] ~ /^[0-9a-f]+$/ && (length(parts[j]) == 2 || length(parts[j]) == 8); ++j)
        code = code parts[j]
    if (code == "" || j > n) next
    ++count
    line[count] = $0
    bytes[count] = code
    pc[count] = address
    at[address] = count
    op[count] = parts[j]
    for (++j; j <= n; ++j) operand[count] = operand[count] (operand[count] == "" ? "" : " ") parts[j]
    sub(/ (#|\/\/) .*/, "", operand[count])
}

END {
    for (last = 1; last <= count; ++last) {
        if (op[last] != "jb" && op[last] != "b.lo") continue
        first = at[destination(operand[last])]
        if (!first || first >= last) continue
        gain_ops = dot_ops = 0
        for (i = first; i < last; ++i) {
            gain_ops += is_gain(i)
            dot_ops += is_dot(i)
        }
        if (gain_ops) {
            if (gain_ops != 1 || dot_ops) fail("unexpected gain loop arithmetic")
            check_loop(first, last, "gain" ++gains, 1)
        }
        if (dot_ops) {
            if (dot_ops != (isa ~ /^neon/ ? 1 : 2)) fail("unexpected widening multiply count")
            check_loop(first, last, "squares" ++dots, 0)
        }
    }
    if (gains != 2 || dots != 1) fail("expected two gain loops and one widening sum-of-squares loop")

    if (isa == "avx2") {
        while ((getline < ranges) > 0) {
            ++functions
            low[functions] = hex($2)
            high[functions] = hex($3)
            check_ymm_function($1, low[functions], high[functions])
        }
        if (functions != 7) fail("expected seven DWARF function ranges")
        for (i = 1; i <= count; ++i) {
            if (operand[i] !~ /%ymm/) continue
            inside = 0
            for (j = 1; j <= functions; ++j) inside += pc[i] >= low[j] && pc[i] < high[j]
            if (!inside) fail("YMM instruction outside the audited functions: " line[i])
        }
    }
    exit failed
}
