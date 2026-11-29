# Build and release

## Build options

Each component builds for Windows x64 and macOS Apple Silicon. The Mac packages
require macOS 26 or later.

| Option | What it builds |
| --- | --- |
| `all` | All four components |
| `ida_plugins` | IDA loaders and plugins |
| `wcx_plugin` | Kodak BIN packer plugin for Total Commander on Windows and Double Commander on both platforms |
| `dcs_utils` | Kodak DCS command-line tools |
| `dcsremap` | DCSRemap application |

Publishing a GitHub release starts the automatic build. Pushing a branch or
tag, or opening a pull request, does not start a build.

## Build without releasing

1. In GitHub, open **Actions**, select **Component builds**, and click **Run workflow**.
2. Choose a branch and a component, or select `all`. Click **Run workflow**.
3. Download the ZIP packages and checksums from the run's **Artifacts** section.

## Release everything

1. Push the commit you want to release, including the workflow files. Use an
   `release-v` tag with two or three version numbers and push it.

   ```sh
   git tag release-v2026.11.29
   git push origin release-v2026.11.29
   ```

2. In GitHub, create a release using that tag and click **Publish release**.
3. The **Release components** workflow builds the tagged commit. When all
   builds pass, it adds eight ZIPs and their SHA-256 checksums to that release's
   **Assets** section, one ZIP per component and platform.

DCSRemap uses its app version from [`VERSION.txt`](sources/DCSRemap/VERSION.txt)
in its ZIP names, such as `dcsremap-1.3-windows-x64.zip`. The other three
components use the tag's version number.

To release one component, publish a release for its own tag, such as
`dcs_utils-v2026.11.29`.

This workflow requires a release that accepts new assets after publication.
[GitHub's immutable release settings](https://docs.github.com/en/repositories/releasing-projects-on-github/managing-releases-in-a-repository#creating-a-release) control that behavior.
