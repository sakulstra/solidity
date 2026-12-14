{
    function checked_add(x, y) -> sum {
        sum := add(x, y)
        if gt(x, sum) {
            mstore(0, 0x4e487b71)
            revert(0, 4)
        }
    }
    function maybe_escape(c) {
        if c {
            mstore(0, 99)
            if calldataload(64) { leave }
            revert(0, 32)
        }
    }

    let zero := 0
    let thirtyTwo := 32
    let sixtyFour := 64
    let a := calldataload(0)
    let b := calldataload(32)
    mstore(zero, a)
    mstore(thirtyTwo, b)
    let slot := keccak256(zero, sixtyFour)
    sstore(slot, a)

    // Inlined terminating branch writing memory and storage must not invalidate knowledge.
    if calldataload(96) {
        mstore(zero, 123)
        sstore(slot, 456)
        revert(zero, thirtyTwo)
    }

    // Helper that only writes memory on a reverting path must not invalidate knowledge.
    let sum := checked_add(sload(slot), b)

    // No-op mstores of the same values must not invalidate keccak knowledge.
    mstore(zero, a)
    mstore(thirtyTwo, b)
    let slot2 := keccak256(zero, sixtyFour)
    sstore(slot2, add(sum, mload(zero)))

    // Branch that can escape via `leave` before `revert` MUST invalidate memory knowledge.
    maybe_escape(calldataload(128))
    sstore(slot2, mload(zero))
}
// ----
// step: loadResolver
//
// {
//     {
//         let zero := 0
//         let thirtyTwo := 32
//         let sixtyFour := 64
//         let a := calldataload(zero)
//         let b := calldataload(thirtyTwo)
//         mstore(zero, a)
//         mstore(thirtyTwo, b)
//         let slot := keccak256(zero, sixtyFour)
//         sstore(slot, a)
//         if calldataload(96)
//         {
//             mstore(zero, 123)
//             sstore(slot, 456)
//             revert(zero, thirtyTwo)
//         }
//         let sum_1 := checked_add(a, b)
//         mstore(zero, a)
//         mstore(thirtyTwo, b)
//         let slot2 := slot
//         sstore(slot2, add(sum_1, a))
//         maybe_escape(calldataload(128))
//         sstore(slot2, mload(zero))
//     }
//     function checked_add(x, y) -> sum
//     {
//         sum := add(x, y)
//         if gt(x, sum)
//         {
//             let _14 := 0x4e487b71
//             let _15 := 0
//             mstore(_15, _14)
//             revert(_15, 4)
//         }
//     }
//     function maybe_escape(c)
//     {
//         if c
//         {
//             let _18 := 99
//             let _19 := 0
//             mstore(_19, _18)
//             if calldataload(64) { leave }
//             revert(_19, 32)
//         }
//     }
// }
