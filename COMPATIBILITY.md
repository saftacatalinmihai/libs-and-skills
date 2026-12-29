# Versioning and compatibility

The libraries, examples and skills share a repository version. Pin a commit for
unreleased work. Releases use annotated Git tags of the form `vMAJOR.MINOR.PATCH`
on tested commits from `main`. The first planned tag is `v0.1.0`.

* Patch releases preserve public source APIs and the stream wire format. They can
  reject invalid inputs or settings that previously failed silently.
* During 0.x, a minor release can introduce breaking changes. Starting at 1.0,
  breaking changes require a major release. Document migration steps for callers.
* Build all translation units with the same headers and feature flags. Rebuild
  the host and module together after shared layout changes. Recreate sessions
  after library upgrades. In-memory structs have no cross-version ABI guarantee.
* Stream peers must agree on the wire version, schema ID, data layout and codec
  settings. Bump `MS_WIRE_MAGIC` for incompatible protocol changes. Applications
  must change their schema ID when their own wire layout changes.
* Save files written by an older version stay readable. A change to that is a breaking change.
* The core stream library, `marshal_server.h`, `marshal_client.h`, `light_models.h`, and
  `tiny_synth.h` target strict C89 and C++. Marshal integrations need
  C99 or later. The one-port server targets Linux, the client POSIX and Emscripten,
  and save files POSIX. The included hot-reload host targets Linux and raylib 5.5.
* A pack made by `light_models.py` names its format in its first four bytes, and
  `light_models.h` refuses any other. Changing the format changes that name, so
  make packs again after such an upgrade.

## Release checklist

1. Review the commit history and compatibility impact, including wire and ABI changes.
2. Run the GCC and Clang suites, coverage, benchmark, `make models-test`, `make together-web`,
   `make -C apps/archi test`, and the UI reload check on the merged commit. Check that the
   README examples match the release.
3. Tag that commit with the agreed version and publish the tag with release notes.
