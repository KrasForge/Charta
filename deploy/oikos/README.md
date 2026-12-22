# Chora for Oikos

Copy `apps/chora` and `policies/cilium/chora` into the same places in KrasForge/Oikos. The image digest
is a placeholder until the `chora` workflow has published an image; `verify-images` refuses it.

The MCP server has no login of its own, so the network policy is its only guard: Techne workers and
Praxis may connect, and Chora itself may connect to nothing, not even DNS. The signing key comes from OpenBao (`apis/chora`, property `CHORA_SIGNING_KEY`, a PEM made by
`chora keygen`).
