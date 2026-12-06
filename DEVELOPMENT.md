# Development checklist

- [ ] Back up a disposable solo save and a co-op test save
- [ ] Confirm the UE4SS developer build can run with the installed game build
- [ ] Generate Lua type files for the current game build
- [ ] Inspect item definitions, inventory components, and stack-limit fields
- [ ] Prototype a configurable stack limit on one common item
- [ ] Verify save/load behavior and prevent item loss or duplication
- [ ] Identify the host-authoritative inventory transfer operation
- [ ] Implement range-limited quickstack with config validation
- [ ] Test host and client views, full destinations, partial transfers, batteries, and disconnects
- [ ] Recheck behavior after game updates
