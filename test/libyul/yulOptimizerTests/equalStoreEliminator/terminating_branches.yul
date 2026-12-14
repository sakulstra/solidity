{
    function checked_helper(c) {
        if c {
            mstore(0, 999)
            sstore(0, 999)
            revert(0, 32)
        }
    }

    function maybe_leave(a, c1, c2) {
        if c1 {
            mstore(a, 777)
            if c2 { leave }
            revert(0, 32)
        }
    }

    let a := 0
    let b := calldataload(0)
    let c := 123
    mstore(a, b)
    sstore(a, b)

    if calldataload(32) {
        mstore(a, c)
        sstore(a, c)
        revert(a, 32)
    }

    checked_helper(calldataload(64))

    // Both equal stores should be eliminated because all intervening writes terminated.
    mstore(a, b)
    sstore(a, b)

    // Helper that can escape via `leave` before `revert` must invalidate memory, so `mstore(a, b)` is kept.
    maybe_leave(a, calldataload(96), calldataload(128))
    mstore(a, b)

    for {} calldataload(160) {} {
        if calldataload(192) {
            mstore(a, c)
            if calldataload(224) { break }
            revert(a, 32)
        }
    }
    // Must NOT be eliminated because the loop could break after `mstore(a, c)`.
    mstore(a, b)
}
// ----
// step: equalStoreEliminator
//
// {
//     let a_1 := 0
//     let b := calldataload(0)
//     let c_2 := 123
//     mstore(a_1, b)
//     sstore(a_1, b)
//     if calldataload(32)
//     {
//         mstore(a_1, c_2)
//         sstore(a_1, c_2)
//         revert(a_1, 32)
//     }
//     checked_helper(calldataload(64))
//     maybe_leave(a_1, calldataload(96), calldataload(128))
//     mstore(a_1, b)
//     for { } calldataload(160) { }
//     {
//         if calldataload(192)
//         {
//             mstore(a_1, c_2)
//             if calldataload(224) { break }
//             revert(a_1, 32)
//         }
//     }
//     mstore(a_1, b)
//     function checked_helper(c)
//     {
//         if c
//         {
//             mstore(0, 999)
//             sstore(0, 999)
//             revert(0, 32)
//         }
//     }
//     function maybe_leave(a, c1, c2)
//     {
//         if c1
//         {
//             mstore(a, 777)
//             if c2 { leave }
//             revert(0, 32)
//         }
//     }
// }
