# Change Log

All notable changes to this project will be documented in this file.

## [1.11.5](https://github.com/dio-az/nginx-vod-module/compare/v1.11.4...v1.11.5) (2026-12-28)

### Bug Fixes

- Fix MP4 stream label parsing for unlabeled sequences ([#200](https://github.com/dio-az/nginx-vod-module/pull/200))

## [1.11.4](https://github.com/dio-az/nginx-vod-module/compare/v1.11.3...v1.11.4) (2026-12-18)

### Bug Fixes

- Log subrequest and upstream on child request errors ([#193](https://github.com/dio-az/nginx-vod-module/pull/193))
- Fix WebVTT cues broken by indented DFXP subtitles ([#191](https://github.com/dio-az/nginx-vod-module/pull/191))
- Fix spurious clip end warning on subtitle segments ([#192](https://github.com/dio-az/nginx-vod-module/pull/192))

## [1.11.3](https://github.com/dio-az/nginx-vod-module/compare/v1.11.2...v1.11.3) (2026-11-30)

### Security

- Reject path traversal in multi-URI requests ([GHSA-cqq6-p87v-vcg6](https://github.com/dio-az/nginx-vod-module/security/advisories/GHSA-cqq6-p87v-vcg6))
- Fix HLS master playlist buffer overflow for I-frame variants ([GHSA-f854-m8mm-vf74](https://github.com/dio-az/nginx-vod-module/security/advisories/GHSA-f854-m8mm-vf74))
- Cap thumbnail output dimensions and free codec buffers early ([GHSA-97hp-m5w6-hvj5](https://github.com/dio-az/nginx-vod-module/security/advisories/GHSA-97hp-m5w6-hvj5))
- Reject out-of-range track indices ([GHSA-rrrv-xfph-3rmr](https://github.com/dio-az/nginx-vod-module/security/advisories/GHSA-rrrv-xfph-3rmr))

### Bug Fixes

- Fix subtitle segment content type ([#179](https://github.com/dio-az/nginx-vod-module/pull/179))
- Ensure sidx matches the actual segment size ([#178](https://github.com/dio-az/nginx-vod-module/pull/178))
- Write track `language` in mdhd atom ([#177](https://github.com/dio-az/nginx-vod-module/pull/177))

## [1.11.2](https://github.com/dio-az/nginx-vod-module/compare/v1.11.1...v1.11.2) (2026-11-02)

### Bug Fixes

- Add missing modules to Docker image ([#176](https://github.com/dio-az/nginx-vod-module/pull/176))

## [1.11.1](https://github.com/dio-az/nginx-vod-module/compare/v1.11.0...v1.11.1) (2026-10-30)

### Bug Fixes

- Add missing Docker image tags ([#174](https://github.com/dio-az/nginx-vod-module/pull/174))

## [1.11.0](https://github.com/dio-az/nginx-vod-module/compare/v1.10.1...v1.11.0) (2026-10-30)

### Features

- Publish Docker images to GHCR ([#172](https://github.com/dio-az/nginx-vod-module/pull/172))
- Prepare Docker image for publishing ([#171](https://github.com/dio-az/nginx-vod-module/pull/171))

## [1.10.1](https://github.com/dio-az/nginx-vod-module/compare/v1.10.0...v1.10.1) (2026-10-06)

### Bug Fixes

- Rename `strrchr` helper to avoid collision ([#163](https://github.com/dio-az/nginx-vod-module/pull/163))

## [1.10.0](https://github.com/dio-az/nginx-vod-module/compare/v1.9.3...v1.10.0) (2026-09-25)

**Config directives and runtime behavior remain unchanged.** This release updates build requirements to match modern distros like Ubuntu 24.04 LTS (NGINX 1.24, FFmpeg 6.1) and the CI test matrix.

> [!IMPORTANT]
> Building this module requires **NGINX v1.23.0+** and **FFmpeg v5.1+** (*v6.1+ recommended*). Older versions fail at build time. Use an active NGINX release (mainline or stable) for upstream security patches.

### ⚠ BREAKING CHANGES

- Drop support for NGINX below v1.23 ([#126](https://github.com/dio-az/nginx-vod-module/pull/126))
- Drop support for FFmpeg below v5.1 ([#72](https://github.com/dio-az/nginx-vod-module/pull/72))

### Features

- Add support for DASH accessibility ([#158](https://github.com/dio-az/nginx-vod-module/pull/158))
- Refactor codebase to follow modern NGINX conventions ([#153](https://github.com/dio-az/nginx-vod-module/pull/153))
- Add HLS I-frame playlist support for fMP4 ([#151](https://github.com/dio-az/nginx-vod-module/pull/151))

### Bug Fixes

- Remove trailing space from HEAD method ([#156](https://github.com/dio-az/nginx-vod-module/pull/156))
- Fix accurate manifest durations after keyframe-aligned clipping ([#149](https://github.com/dio-az/nginx-vod-module/pull/149))
- Fix subrequest buffer allocation when using `proxy_cache` ([#150](https://github.com/dio-az/nginx-vod-module/pull/150))
- Fix deprecation warning in thumbnail resizing ([#147](https://github.com/dio-az/nginx-vod-module/pull/147))

## [1.9.3](https://github.com/dio-az/nginx-vod-module/compare/v1.9.2...v1.9.3) (2026-09-14)

### Bug Fixes

- Fix `reference_count` size in sidx64 atom ([#146](https://github.com/dio-az/nginx-vod-module/pull/146))
- Fix media set string array parsing ([#143](https://github.com/dio-az/nginx-vod-module/pull/143))

## [1.9.2](https://github.com/dio-az/nginx-vod-module/compare/v1.9.1...v1.9.2) (2026-09-08)

### Bug Fixes

- Fix code scanning alerts ([#140](https://github.com/dio-az/nginx-vod-module/pull/140))

## [1.9.1](https://github.com/dio-az/nginx-vod-module/compare/v1.9.0...v1.9.1) (2026-07-20)

### Bug Fixes

- Make thumbnail selection frame-accurate ([#133](https://github.com/dio-az/nginx-vod-module/pull/133))
- Honor sample aspect ratio (SAR) for thumb size calculations ([#96](https://github.com/dio-az/nginx-vod-module/pull/96))

## [1.9.0](https://github.com/dio-az/nginx-vod-module/compare/v1.8.1...v1.9.0) (2026-07-08)

Error status codes are more precise now: missing objects return `404` instead of `502`.

> [!IMPORTANT]
> Review negative cache TTLs and `4xx` and `5xx`-based alerts accordingly.

### Features

- Improve upstream error status handling ([#120](https://github.com/dio-az/nginx-vod-module/pull/120))
- Expose the next segment URI for prefetch hints ([#119](https://github.com/dio-az/nginx-vod-module/pull/119))

### Bug Fixes

- Fix cbcs `default_KID` for modern EME playback ([#128](https://github.com/dio-az/nginx-vod-module/pull/128))
- Fix module version reporting ([#127](https://github.com/dio-az/nginx-vod-module/pull/127))

## [1.8.1](https://github.com/dio-az/nginx-vod-module/compare/v1.8.0...v1.8.1) (2026-06-05)

### Bug Fixes

- Fix truncated cbcs fMP4 video segments ([#118](https://github.com/dio-az/nginx-vod-module/pull/118))

## [1.8.0](https://github.com/dio-az/nginx-vod-module/compare/v1.7.4...v1.8.0) (2026-06-01)

### Features

- Double max sequence limit ([#113](https://github.com/dio-az/nginx-vod-module/pull/113))

## [1.7.4](https://github.com/dio-az/nginx-vod-module/compare/v1.7.3...v1.7.4) (2026-05-26)

### Bug Fixes

- Fix HLS encryption method validation ([#110](https://github.com/dio-az/nginx-vod-module/pull/110))

## [1.7.3](https://github.com/dio-az/nginx-vod-module/compare/v1.7.2...v1.7.3) (2026-05-25)

### Bug Fixes

- Detach pool-owned extradata before decoder teardown ([#109](https://github.com/dio-az/nginx-vod-module/pull/109))

## [1.7.2](https://github.com/dio-az/nginx-vod-module/compare/v1.7.1...v1.7.2) (2026-05-18)

### Bug Fixes

- Fix incorrect segment reporting for sources with offset ([#100](https://github.com/dio-az/nginx-vod-module/pull/100))
- Skip headers without named field offsets ([#104](https://github.com/dio-az/nginx-vod-module/pull/104))

## [1.7.1](https://github.com/dio-az/nginx-vod-module/compare/v1.7.0...v1.7.1) (2026-05-06)

### Bug Fixes

- Set thumb resize output format to YUVJ420P ([#94](https://github.com/dio-az/nginx-vod-module/pull/94))

## [1.7.0](https://github.com/dio-az/nginx-vod-module/compare/v1.6.0...v1.7.0) (2026-03-25)

### Features

- Improve atom write readability ([#77](https://github.com/dio-az/nginx-vod-module/pull/77))

### Bug Fixes

- Fix bandwidth reporting in HLS/DASH ([#91](https://github.com/dio-az/nginx-vod-module/pull/91))

## [1.6.0](https://github.com/dio-az/nginx-vod-module/compare/v1.5.4...v1.6.0) (2025-10-29)

### Features

- Build against multiple FFmpeg versions ([#71](https://github.com/dio-az/nginx-vod-module/pull/71))

## [1.5.4](https://github.com/dio-az/nginx-vod-module/compare/v1.5.3...v1.5.4) (2025-09-16)

### Bug Fixes

- Ensure that DASH audio channels are correct ([#66](https://github.com/dio-az/nginx-vod-module/pull/66))
- Fix prometheus response `content-type` ([#65](https://github.com/dio-az/nginx-vod-module/pull/65))

## [1.5.3](https://github.com/dio-az/nginx-vod-module/compare/v1.5.2...v1.5.3) (2025-08-28)

### Bug Fixes

- Fix DASH representation ID for single sequence, again ([#60](https://github.com/dio-az/nginx-vod-module/pull/60))

## [1.5.2](https://github.com/dio-az/nginx-vod-module/compare/v1.5.1...v1.5.2) (2025-08-10)

### Bug Fixes

- Ensure C23 standard compatibility ([#53](https://github.com/dio-az/nginx-vod-module/pull/53))

## [1.5.1](https://github.com/dio-az/nginx-vod-module/compare/v1.5.0...v1.5.1) (2025-07-31)

### Bug Fixes

- Avoid unnecessary heap alloc in HLS ([#49](https://github.com/dio-az/nginx-vod-module/pull/49))

## [1.5.0](https://github.com/dio-az/nginx-vod-module/compare/v1.4.0...v1.5.0) (2025-07-17)

### Features

- Add HLS session key support ([#46](https://github.com/dio-az/nginx-vod-module/pull/46))

### Bug Fixes

- Remove `libxml2` deprecation error ([#45](https://github.com/dio-az/nginx-vod-module/pull/45))

## [1.4.0](https://github.com/dio-az/nginx-vod-module/compare/v1.3.0...v1.4.0) (2025-07-08)

### Features

- Add multi-DRM support for HLS SAMPLE-AES-CTR ([#42](https://github.com/dio-az/nginx-vod-module/pull/42))

## [1.3.0](https://github.com/dio-az/nginx-vod-module/compare/v1.2.0...v1.3.0) (2025-06-29)

### Features

- Improve encrypted DASH packager constants ([#41](https://github.com/dio-az/nginx-vod-module/pull/41))
- Extend video range SDR support ([#39](https://github.com/dio-az/nginx-vod-module/pull/39))
- Add video range HLG support ([#38](https://github.com/dio-az/nginx-vod-module/pull/38))
- Improve DASH packager constants ([#37](https://github.com/dio-az/nginx-vod-module/pull/37))

## [1.2.0](https://github.com/dio-az/nginx-vod-module/compare/v1.1.0...v1.2.0) (2025-06-10)

### Features

- Allow HLS version tuning ([#34](https://github.com/dio-az/nginx-vod-module/pull/34))
- Improve HLS builder memory usage and constants ([#33](https://github.com/dio-az/nginx-vod-module/pull/33))
- Set HLS version based on feature ([#32](https://github.com/dio-az/nginx-vod-module/pull/32))

### Bug Fixes

- Fix regression in DRM-enabled HLS builder ([#36](https://github.com/dio-az/nginx-vod-module/pull/36))
- Fix HLS version merge ([#35](https://github.com/dio-az/nginx-vod-module/pull/35))

## [1.1.0](https://github.com/dio-az/nginx-vod-module/compare/v1.0.0...v1.1.0) (2025-05-16)

### Features

- Update minimum HLS version ([#26](https://github.com/dio-az/nginx-vod-module/pull/26))
- Add HLS independent segments tag ([#25](https://github.com/dio-az/nginx-vod-module/pull/25))

### Bug Fixes

- Ensure that DASH request version is correct ([#28](https://github.com/dio-az/nginx-vod-module/pull/28))

## [1.0.0](https://github.com/dio-az/nginx-vod-module/compare/26f06877b0f2a2336e59cda93a3de18d7b23a3e2...v1.0.0) (2025-05-06)

### ⚠ BREAKING CHANGES

- Drop support for HDS and MSS ([#13](https://github.com/dio-az/nginx-vod-module/pull/13))
- Improve compliance with DASH specification ([#11](https://github.com/dio-az/nginx-vod-module/pull/11))
- Use last audio track assuming higher bitrate ([#9](https://github.com/dio-az/nginx-vod-module/pull/9))

### Features

- Add quick development setup ([#20](https://github.com/dio-az/nginx-vod-module/pull/20))
- Support sequence ID in the representation ID ([#17](https://github.com/dio-az/nginx-vod-module/pull/17))
- Add HLS characteristics support ([#6](https://github.com/dio-az/nginx-vod-module/pull/6))
- Add DASH role scheme support ([#5](https://github.com/dio-az/nginx-vod-module/pull/5))
- Update CI dependencies ([#4](https://github.com/dio-az/nginx-vod-module/pull/4))

### Bug Fixes

- Fix DASH representation ID for single sequence ([#23](https://github.com/dio-az/nginx-vod-module/pull/23))
- Ensure that clock_gettime check works ([#22](https://github.com/dio-az/nginx-vod-module/pull/22))
- Ensure that lang and label are not empty ([#12](https://github.com/dio-az/nginx-vod-module/pull/12))
- Ensure that track grouping is correct ([#10](https://github.com/dio-az/nginx-vod-module/pull/10))
- Ensure that each audio group has a default ([#8](https://github.com/dio-az/nginx-vod-module/pull/8))
- Ensure that sequence autoselect is enabled by default ([#7](https://github.com/dio-az/nginx-vod-module/pull/7))
- Ensure that media info inherits the sequence tags ([#1](https://github.com/dio-az/nginx-vod-module/pull/1))

> For previous versions please check at
[`kaltura/nginx-vod-module/CHANGELOG.md`](https://github.com/kaltura/nginx-vod-module/blob/26f06877b0f2a2336e59cda93a3de18d7b23a3e2/CHANGELOG.md).
