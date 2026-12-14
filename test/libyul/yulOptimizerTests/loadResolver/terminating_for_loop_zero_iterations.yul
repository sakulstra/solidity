{
    let zero := 0
    let thirtyTwo := 32
    let a := 1
    let b := 2

    // Loop body terminates unconditionally on iteration 1, but if condition is 0
    // the loop executes 0 iterations, so mload(zero) after the loop must NOT resolve to `b`.
    mstore(zero, a)
    for {} calldataload(0) {} {
        mstore(zero, b)
        revert(zero, thirtyTwo)
    }
    sstore(zero, mload(zero))

    // Same with a nested bare block inside the loop body.
    mstore(zero, a)
    for {} calldataload(32) {} {
        {
            mstore(zero, b)
            revert(zero, thirtyTwo)
        }
    }
    sstore(thirtyTwo, mload(zero))

    // Loop body that only writes inside an unconditionally terminating `if` branch
    // never modifies memory on any continuing path (0 or more iterations), so mload(zero) resolves to `a`.
    mstore(zero, a)
    for {} calldataload(64) {} {
        if calldataload(96) {
            mstore(zero, b)
            revert(zero, thirtyTwo)
        }
    }
    sstore(64, mload(zero))
}
// ----
// step: loadResolver
//
// {
//     {
//         let zero := 0
//         let thirtyTwo := 32
//         let a := 1
//         let b := 2
//         mstore(zero, a)
//         for { } calldataload(zero) { }
//         {
//             mstore(zero, b)
//             revert(zero, thirtyTwo)
//         }
//         sstore(zero, mload(zero))
//         mstore(zero, a)
//         for { } calldataload(thirtyTwo) { }
//         {
//             mstore(zero, b)
//             revert(zero, thirtyTwo)
//         }
//         sstore(thirtyTwo, mload(zero))
//         mstore(zero, a)
//         for { } calldataload(64) { }
//         {
//             if calldataload(96)
//             {
//                 mstore(zero, b)
//                 revert(zero, thirtyTwo)
//             }
//         }
//         sstore(64, a)
//     }
// }
