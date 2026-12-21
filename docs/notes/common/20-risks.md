# Risks

- **Bricking.** A failed flash may leave the E-P2 unrecoverable. Experiment on a cheap used spare body. Camera test 1 hung at boot and was recovered from the card, because the card updater runs before the hook. A patch that breaks code earlier in the boot would not be recoverable that way.
- **Performance.** The older processor may not run grain or halation fast enough. If so, keep colour looks only, or apply grain to the JPEG only.
- **Mostly LLM-written code.** Fovea's README says most of its reverse engineering was done with LLMs. Verify the docs against the disassembly rather than trusting them as written.