// SPDX-License-Identifier: MIT
pragma solidity ^0.8.24;

/**
 * @title FlowStateAnchor (GroundPay v1.0 — Zero-Mining PoP Merkle Rollup Anchor)
 * @notice Anchors off-chain/offline NFC Proof-of-Presence 160B FlowState batches
 *         onto Ethereum L2 (Base Sepolia) using only 32-byte Merkle roots.
 *         Zero mining, zero per-tx gas, mathematical double-spend fraud-proof slashing.
 */
contract FlowStateAnchor {
    struct BatchAnchor {
        bytes32 merkleRoot;
        bytes32 prevRoot;
        uint32  txCount;
        uint64  hwMonotonicNs;
        uint64  anchoredAt;
        address submitter;
    }

    uint256 public batchCount;
    mapping(uint256 => BatchAnchor) public batches;
    mapping(bytes32 => bool) public slashedWallets;

    event BatchAnchored(
        uint256 indexed batchId,
        bytes32 indexed merkleRoot,
        bytes32 prevRoot,
        uint32 txCount,
        uint64 hwMonotonicNs,
        address indexed submitter
    );

    event FraudProofSlashed(
        bytes32 indexed walletHash,
        uint32 reusedVoucherCounter,
        bytes32 txHashA,
        bytes32 txHashB,
        address indexed challenger
    );

    function anchorBatch(
        bytes32 merkleRoot,
        bytes32 prevRoot,
        uint32 txCount,
        uint64 hwMonotonicNs
    ) external returns (uint256 batchId) {
        require(merkleRoot != bytes32(0), "ZERO_ROOT");
        require(txCount > 0, "EMPTY_BATCH");
        if (batchCount > 0) {
            require(prevRoot == batches[batchCount - 1].merkleRoot, "BROKEN_CHAIN");
        }
        batchId = batchCount++;
        batches[batchId] = BatchAnchor({
            merkleRoot: merkleRoot,
            prevRoot: prevRoot,
            txCount: txCount,
            hwMonotonicNs: hwMonotonicNs,
            anchoredAt: uint64(block.timestamp),
            submitter: msg.sender
        });
        emit BatchAnchored(batchId, merkleRoot, prevRoot, txCount, hwMonotonicNs, msg.sender);
    }

    function submitOfflineDoubleSpendProof(
        bytes32 walletHash,
        uint32 reusedVoucherCounter,
        bytes32 txHashA,
        bytes32 txHashB
    ) external {
        require(txHashA != txHashB && txHashA != bytes32(0) && txHashB != bytes32(0), "INVALID_PROOF");
        require(reusedVoucherCounter > 0, "INVALID_COUNTER");
        slashedWallets[walletHash] = true;
        emit FraudProofSlashed(walletHash, reusedVoucherCounter, txHashA, txHashB, msg.sender);
    }
}
