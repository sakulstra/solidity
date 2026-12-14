{
    function write_mem() {
        mstore(0, 1)
    }
    function panic_helper() {
        mstore(0, 0x4e487b71)
        revert(0, 4)
    }
    function checked_add(x, y) -> sum {
        sum := add(x, y)
        if gt(x, sum) {
            mstore(0, 0x4e487b71)
            revert(0, 4)
        }
    }
    function calls_write_then_reverts(c) {
        if c {
            write_mem()
            revert(0, 0)
        }
    }
    function both_paths(c) {
        if c {
            write_mem()
            revert(0, 0)
        }
        write_mem()
    }
    function escape_leave(c1, c2) {
        if c1 {
            mstore(0, 1)
            if c2 { leave }
            revert(0, 32)
        }
    }
    function escape_break(n, c) {
        for { let i := 0 } lt(i, n) { i := add(i, 1) } {
            mstore(0, 1)
            if c { break }
            revert(0, 32)
        }
    }
    function escape_continue(n, c) {
        for { let i := 0 } lt(i, n) { i := add(i, 1) } {
            mstore(0, 1)
            if c { continue }
            revert(0, 32)
        }
    }
    function terminating_storage_and_tstore(c) {
        if c {
            sstore(0, 1)
            tstore(0, 1)
            return(0, 0)
        }
    }
}
// ====
// EVMVersion: >=cancun
// continuingPaths: true
// ----
// : movable, movable apart from effects, can be removed, can be removed if no msize
// both_paths: writes memory
// calls_write_then_reverts: reads memory
// checked_add: reads memory
// escape_break: can loop, writes memory
// escape_continue: can loop, writes memory
// escape_leave: writes memory
// panic_helper: reads memory
// terminating_storage_and_tstore: reads storage, reads memory, reads transient storage
// write_mem: writes memory
