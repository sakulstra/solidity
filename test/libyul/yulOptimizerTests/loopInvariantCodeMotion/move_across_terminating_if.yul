{
    function checked_helper(x) {
        if x {
            mstore(0, 1)
            revert(0, 32)
        }
    }

    let ptr := 64
    let len := 32

    // Can hoist `mload` and `keccak256` across terminating `if` and `checked_helper`.
    let i := 0
    for {} lt(i, 10) { i := add(i, 1) } {
        if gt(i, 5) {
            mstore(0, 2)
            revert(0, 32)
        }
        checked_helper(calldataload(0))
        let v := mload(ptr)
        let h := keccak256(ptr, len)
        sstore(i, add(v, h))
    }

    // Must NOT hoist `mload` past a sequential `mstore` in the same terminating loop body.
    let j := 0
    for {} lt(j, 10) { j := add(j, 1) } {
        mstore(ptr, 1)
        let v2 := mload(ptr)
        mstore(ptr, v2)
        revert(ptr, len)
    }

    // Must NOT hoist `mload` if the `if` branch can `break` after `mstore`.
    let k := 0
    for {} lt(k, 10) { k := add(k, 1) } {
        if gt(k, 5) {
            mstore(ptr, 2)
            if calldataload(32) { break }
            revert(ptr, len)
        }
        let v3 := mload(ptr)
        sstore(k, v3)
    }
}
// ----
// step: loopInvariantCodeMotion
//
// {
//     let ptr := 64
//     let len := 32
//     let i := 0
//     let v := mload(ptr)
//     let h := keccak256(ptr, len)
//     for { } lt(i, 10) { i := add(i, 1) }
//     {
//         if gt(i, 5)
//         {
//             mstore(0, 2)
//             revert(0, 32)
//         }
//         checked_helper(calldataload(0))
//         sstore(i, add(v, h))
//     }
//     let j := 0
//     for { } lt(j, 10) { j := add(j, 1) }
//     {
//         mstore(ptr, 1)
//         let v2 := mload(ptr)
//         mstore(ptr, v2)
//         revert(ptr, len)
//     }
//     let k := 0
//     for { } lt(k, 10) { k := add(k, 1) }
//     {
//         if gt(k, 5)
//         {
//             mstore(ptr, 2)
//             if calldataload(32) { break }
//             revert(ptr, len)
//         }
//         let v3 := mload(ptr)
//         sstore(k, v3)
//     }
//     function checked_helper(x)
//     {
//         if x
//         {
//             mstore(0, 1)
//             revert(0, 32)
//         }
//     }
// }
