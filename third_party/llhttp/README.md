# llhttp, release/v9.5.0

Portable release-generated C parser and public header from the
[official upstream release tree](https://github.com/nodejs/llhttp/tree/release/v9.5.0).
No local modifications, generated build script, JavaScript, CMake fetch, SIMD
requirement, shared DLL, runtime download, or implicit dependency update.
The Daste build includes this MIT notice in its existing LICENSE.txt.

Reproduce from https://codeload.github.com/nodejs/llhttp/tar.gz/refs/tags/release/v9.5.0
(43,107 bytes; SHA-256
`956d68fbe263eecd774aadc4e8880fdb380526f712745ab4ee1402d251a3b362`).
Verify the archive before extracting. Keep exactly these original members
below the release archive root. Compare their SHA-256s after extraction:

```
628168d68bb5a8a17e0bbefb3bd74e326e1edc20583d76f52f457c82c921867d  LICENSE
47ecc66bbd19aa6a50c16d4e3a1b3ece50a687a4bbc08defd719056a5e5f6d1a  include/llhttp.h
5991f488c37fd8ac14a6601ec66cf314894c3ab17136bf1b4a334fd56ad8996c  src/api.c
a1f2b23168f8e9b5bfa464c89027d3ca259fc649ae3d7e72bfff997d1aeb5d72  src/http.c
a40d8546ea80981acab811bade686fbeaf2d595ffce158de81f965ddd189f36b  src/llhttp.c
```

For a dependency update, review the tagged upstream diff and security
advisories, check the new archive and file digests independently, retain
the license notice and rerun the native transport boundary / SDK suites.
