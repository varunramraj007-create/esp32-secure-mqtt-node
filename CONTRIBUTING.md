# Contributing

1. **Run the host tests first:** `make -C tests` (Ubuntu or WSL). They need no board.
2. **Keep hardware-free logic hardware-free.** Pure C (topics, command parsing,
   the connection state machine, back-off, Home Assistant discovery JSON,
   validation) goes in `components/node_core/`, with a test in `tests/`.
   Write the test first.
3. **Build without warnings:** `idf.py build` must not print any `warning:` lines.
4. **Check the scripts:** `bash -n linux/setup_broker.sh linux/espctl`.
   Keep them LF-only (`.gitattributes` does this for you).
5. **If you change a topic, a payload, a setup field, a pin or a broker step,
   update `README.md`** in the same pull request.
6. **Never trust input:** validate every MQTT payload, every setup-page field
   and every value read back from NVS. Never add a plain-text (non-TLS) MQTT path.
7. **Never commit secrets:** no real passwords, CA keys or `credentials` files.
8. Commit messages: `feat: ...`, `fix: ...`, `docs: ...`, `test: ...`, `ci: ...`.
