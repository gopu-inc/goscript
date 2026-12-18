# Genv

Genv creates project-local GoScript environments in `./envs/<name>`. Each
environment has `bin`, `include`, `lib/goscript` and `packages` directories,
a `gsvenv.cfg` file, and a shell activation script at `bin/activate`.

Run it from a project that contains the GoScript `lib` directory:

```sh
gd -c genv init dev
source envs/dev/bin/activate
gd -c genv info dev
deactivate
```

Commands:

- `init <name>` creates an environment and copies the project's GoScript library.
- `list` lists the environments in the current directory.
- `info <name>` displays its paths and configuration.
- `activate <name>` prints the `source` command; sourcing must happen in the
  caller's shell so its variables can change.
- `env <name>` starts an interactive Bash shell with a `(name env) user@host:~#`
  prompt. Type `exit` to return to the previous shell.
- `sync <name>` refreshes the environment's GoScript library from `./lib`.
- `remove <name>` removes an environment created by Genv.

Names use letters, numbers, dots, underscores, `@`, and dashes. Genv rejects
path separators and only removes a directory that has its `gsvenv.cfg` marker.
During creation and sync, available `gd`, `gld`, and `gbc` executables are copied
into the environment's `bin` directory.
