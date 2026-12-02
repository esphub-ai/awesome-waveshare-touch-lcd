import assert from "node:assert/strict";
import { createHash, randomUUID } from "node:crypto";
import { mkdtemp, mkdir, rm, writeFile } from "node:fs/promises";
import http from "node:http";
import { tmpdir } from "node:os";
import { join } from "node:path";
import test from "node:test";
import { planBuilds, shardTargets } from "../scripts/plan.mjs";
import {
  parseAppImageHeader,
  publishReleaseDir,
  registerMissingProjects,
  syncProjectMetadata,
  validateReleaseBuild,
} from "../scripts/publish.mjs";
import {
  detectImageContentType,
  loadProject,
  parseDataSubtype,
  supportedBoards,
  validateRepo,
} from "../scripts/validate.mjs";

const sha256 = (bytes) => createHash("sha256").update(bytes).digest("hex");

function makeFakeAppBin({
  chipId = 9,
  version = "1.0.0",
  projectName = "rgb-blink",
  idfVersion = "v5.5.4",
  elfShaHex = "ab".repeat(32),
  extraBytes = 64,
} = {}) {
  const buf = Buffer.alloc(288 + extraBytes, 0);
  buf[0] = 0xe9;
  buf.writeUInt16LE(chipId, 12);
  buf.writeUInt32LE(0xabcd5432, 32);
  buf.write(version, 48, 32, "ascii");
  buf.write(projectName, 80, 32, "ascii");
  buf.write(idfVersion, 144, 32, "ascii");
  Buffer.from(elfShaHex, "hex").copy(buf, 176);
  buf.fill(0x42, 288);
  return buf;
}

function makeFakeWebp(payload = "demo") {
  const body = Buffer.from(payload, "utf8");
  const buf = Buffer.alloc(12 + body.length);
  buf.write("RIFF", 0, "ascii");
  buf.writeUInt32LE(4 + body.length, 4);
  buf.write("WEBP", 8, "ascii");
  body.copy(buf, 12);
  return buf;
}

test("repository passes full manifest and entrypoint validation", async () => {
  const { sdk, projects } = await validateRepo();
  assert.match(sdk.tag, /^v\d+\.\d+\.\d+/);
  const expectedSlugs = [
    "boot-button",
    "brookesia-phone",
    "c6-touch-lcd-1-47-chip-info",
    "dualeye-1-28-factory-demo",
    "lcd-1-28-hello-display",
    "lcd-1-46-1-85-factory-demo",
    "lcd-1-46-backlight",
    "lcd-1-47-hello-display",
    "lcd-1-69-lvgl-widgets-demo",
    "lcd-1-85-display-color-bars",
    "lcd-1-85b-factory-demo",
    "lcd-2-1-display-color-bars",
    "lcd-2-1b-backlight",
    "lcd-2-8-hello-display",
    "lcd-2-8-music-test",
    "lcd-2-8c-display-color-bars",
    "lcd-2-camera-preview",
    "lcd-2-hello-display",
    "lcd-3-49-v2-factory-demo",
    "lcd-3-49-weather",
    "lcd-3-5-series-factory-demo",
    "lcd-4-3-display-color-bars",
    "lcd-4-3b-display-color-bars",
    "lcd-4-brookesia-phone",
    "lcd-5-display-color-bars",
    "lcd-5b-display-color-bars",
    "lcd-7b-control-panel",
    "lcd-codec-music-player",
    "lcd-rgb-diagnostics",
    "lcd-rgb-lvgl-widgets-demo",
    "lcd-tile-factory-demo",
    "xiaozhi",
  ];
  assert.equal(projects.length, expectedSlugs.length);
  const slugs = projects.map((p) => p.slug);
  for (const expected of expectedSlugs) {
    assert.ok(slugs.includes(expected), `missing expected project ${expected}`);
  }
  let totalTargets = 0;
  for (const p of projects) {
    assert.ok(p.boards.length >= 1);
    for (const b of p.boards) {
      assert.ok(supportedBoards.has(b), `unexpected board ${b}`);
      totalTargets++;
    }
    assert.equal(p.repo_path, `projects/${p.slug}`);
  }
  assert.equal(totalTargets, 49);
});

test("parseDataSubtype accepts named and numeric data subtypes", () => {
  assert.equal(parseDataSubtype("littlefs"), 0x83);
  assert.equal(parseDataSubtype(" SPIFFS "), 0x82);
  assert.equal(parseDataSubtype("fat"), 0x81);
  assert.equal(parseDataSubtype("0x40"), 0x40);
  assert.equal(parseDataSubtype(0x41), 0x41);
  assert.equal(parseDataSubtype("0xff"), null);
  assert.equal(parseDataSubtype(255), null);
  assert.equal(parseDataSubtype("model"), null);
  assert.equal(parseDataSubtype(true), null);
});

test("loadProject validates optional partitions.json tail layouts", async () => {
  const work = await mkdtemp(join(tmpdir(), "esphub-partitions-test-"));
  const dir = join(work, "projects", "demo");
  await mkdir(dir, { recursive: true });
  await writeFile(join(dir, "main.c"), "void app_main(void) {}\n");
  await writeFile(
    join(dir, "project.json"),
    JSON.stringify({ name: "Demo", description: "Test", boards: ["waveshare/esp32-s3-touch-lcd-1-46"] }),
  );
  const load = () => loadProject("demo", { root: work, allowMissingId: true });
  const writeLayout = (layout) => writeFile(join(dir, "partitions.json"), JSON.stringify(layout));
  try {
    assert.equal((await load()).partitions, undefined);

    await writeLayout({
      app_slot_size: 0x800000,
      partitions: [
        { label: "model", type: "data", subtype: "spiffs", size: 0x300000, image: true },
        { label: "data", subtype: "littlefs", size: 0x100000 },
      ],
    });
    assert.deepEqual((await load()).partitions, {
      app_slot_size: 0x800000,
      partitions: [
        { label: "model", type: 1, subtype: 0x82, size: 0x300000, image: true },
        { label: "data", type: 1, subtype: 0x83, size: 0x100000, image: false },
      ],
    });

    await writeLayout({
      app_slot_size: 0x800000,
      partitions: [{ label: "data", subtype: "littlefs", size: 0x5e0000 }],
    });
    assert.equal((await load()).partitions.partitions[0].size, 0x5e0000);

    const invalid = [
      [{ app_slot_size: 0x800001, partitions: [] }, /invalid app_slot_size/],
      [{ app_slot_size: 0x800000, partitions: [], extra: 1 }, /unexpected key/],
      [{ app_slot_size: 0x800000, partitions: [{ label: "nvs", subtype: "nvs", size: 4096 }] }, /reserved/],
      [
        {
          app_slot_size: 0x800000,
          partitions: [
            { label: "a", subtype: "fat", size: 4096 },
            { label: "a", subtype: "fat", size: 4096 },
          ],
        },
        /duplicate/,
      ],
      [{ app_slot_size: 0x800000, partitions: [{ label: "a", subtype: "fat", size: 4095 }] }, /size/],
      [{ app_slot_size: 0x800000, partitions: [{ label: "a", subtype: "bogus", size: 4096 }] }, /subtype/],
      [{ app_slot_size: 0x800000, partitions: [{ label: "a", type: "app", subtype: "fat", size: 4096 }] }, /type/],
      [{ app_slot_size: 0x800000, partitions: [{ label: "a", subtype: "fat", size: 4096, image: "yes" }] }, /image/],
      [
        { app_slot_size: 0x800000, partitions: [{ label: "a", subtype: "fat", size: 0x600000 }] },
        /exceeds 16 MiB mutable tail/,
      ],
    ];
    for (const [layout, pattern] of invalid) {
      await writeLayout(layout);
      await assert.rejects(load(), pattern, JSON.stringify(layout));
    }
  } finally {
    await rm(work, { recursive: true, force: true });
  }
});

test("detectImageContentType checks magic headers and extensions", () => {
  assert.equal(detectImageContentType(makeFakeWebp(), "cover.webp"), "image/webp");
  assert.equal(detectImageContentType(makeFakeWebp(), "cover.png"), null);
  const png = Buffer.from([0x89, 0x50, 0x4e, 0x47, 0x0d, 0x0a, 0x1a, 0x0a, 0, 0, 0, 0]);
  assert.equal(detectImageContentType(png, "shot.png"), "image/png");
  const jpg = Buffer.from([0xff, 0xd8, 0xff, 0xe0, 0, 16, 0x4a, 0x46, 0x49, 0x46, 0, 1]);
  assert.equal(detectImageContentType(jpg, "shot.jpg"), "image/jpeg");
});

test("planBuilds handles initial push, code edits, metadata-only edits, shared inputs, board filter, and tags", async () => {
  const { projects } = await validateRepo();
  const all = projects.map((p) => ({ slug: p.slug, boards: p.boards }));
  const sha = "a".repeat(40);
  const sample = all.find((p) => p.slug === "lcd-1-46-backlight");
  assert.ok(sample);

  const initial = planBuilds({ allProjects: all, changedFiles: null, sha });
  assert.equal(initial.version, "a".repeat(12));
  assert.equal(initial.buildProjects.length, all.length);
  assert.equal(initial.buildTargets.length, 49);
  assert.equal(initial.publish, true);

  const singleEdit = planBuilds({
    allProjects: all,
    changedFiles: [`projects/${sample.slug}/main.c`],
    eventName: "pull_request",
    sha,
  });
  assert.deepEqual(singleEdit.buildProjects, [sample.slug]);
  assert.deepEqual(singleEdit.metadataProjects, [sample.slug]);
  assert.equal(singleEdit.buildTargets.length, sample.boards.length);
  assert.equal(singleEdit.publish, false);

  const metaOnly = planBuilds({
    allProjects: all,
    changedFiles: [`projects/${sample.slug}/project.json`],
    eventName: "push",
    refName: "main",
    sha,
  });
  assert.deepEqual(metaOnly.buildProjects, []);
  assert.deepEqual(metaOnly.buildTargets, []);
  assert.deepEqual(metaOnly.metadataProjects, [sample.slug]);
  assert.deepEqual(metaOnly.shards, []);
  assert.equal(metaOnly.publish, true);

  for (const rest of ["partitions.json", "assets/logo.png", "idf_component.yml"]) {
    const tailEdit = planBuilds({
      allProjects: all,
      changedFiles: [`projects/${sample.slug}/${rest}`],
      eventName: "pull_request",
      sha,
    });
    assert.deepEqual(tailEdit.buildProjects, [sample.slug], `${rest} must be a build input`);
  }

  const sharedEdit = planBuilds({
    allProjects: all,
    changedFiles: ["common/app/sdkconfig.defaults"],
    eventName: "pull_request",
    sha,
  });
  assert.equal(sharedEdit.buildTargets.length, 49);

  const boardFiltered = planBuilds({
    allProjects: all,
    eventName: "workflow_dispatch",
    manualBoard: "waveshare/esp32-s3-touch-lcd-1-46",
    sha,
  });
  assert.ok(boardFiltered.buildTargets.length >= 1);
  for (const t of boardFiltered.buildTargets) {
    assert.ok(t.endsWith(`:${"waveshare/esp32-s3-touch-lcd-1-46"}`));
  }

  const tagged = planBuilds({
    allProjects: all,
    changedFiles: ["README.md"],
    eventName: "push",
    refType: "tag",
    refName: "v1.2.3",
    sha,
  });
  assert.equal(tagged.version, "1.2.3");
  assert.equal(tagged.buildTargets.length, 49);
  assert.equal(tagged.publish, true);
});

test("shardTargets isolates factory demos and groups other targets by board", () => {
  assert.deepEqual(
    shardTargets([
      "b:vendor/board-2",
      "lcd-3-5-series-factory-demo:vendor/board-3",
      "factory-demo:vendor/board-1",
      "lcd-3-5-series-factory-demo:vendor/board-2",
      "a:vendor/board-1",
    ]),
    [
      { shard: 1, targets: ["factory-demo:vendor/board-1"] },
      { shard: 2, targets: ["lcd-3-5-series-factory-demo:vendor/board-2"] },
      { shard: 3, targets: ["lcd-3-5-series-factory-demo:vendor/board-3"] },
      { shard: 4, targets: ["a:vendor/board-1", "b:vendor/board-2"] },
    ],
  );
  const many = shardTargets([
    "a:v/b1", "b:v/b1", "c:v/b1", "d:v/b2", "e:v/b2", "f:v/b2", "g:v/b2",
  ]);
  assert.equal(many.length, 2);
  assert.equal(many[0].targets.length + many[1].targets.length, 7);
});

test("parseAppImageHeader and validateReleaseBuild verify binary integrity", () => {
  const elfSha = "cd".repeat(32);
  const appBytes = makeFakeAppBin({ chipId: 9, elfShaHex: elfSha, idfVersion: "v5.5.4" });
  const header = parseAppImageHeader(appBytes);
  assert.equal(header.chipId, 9);
  assert.equal(header.idfVersion, "5.5.4");
  assert.equal(header.elfSha256, elfSha);

  const descriptor = {
    project_id: randomUUID(),
    board_id: "waveshare/esp32-s3-touch-lcd-1-46",
    soc: "esp32s3",
    version: "abcdef123456",
    sdk_version: "8.2.0",
    idf_version: "5.5.4",
    source_revision: "e".repeat(40),
    app: {
      file: "app.bin",
      size: appBytes.length,
      sha256: sha256(appBytes),
      elf_sha256: elfSha,
    },
  };
  const validated = validateReleaseBuild(descriptor, appBytes);
  assert.equal(validated.app.elf_sha256, elfSha);

  const wrongChip = makeFakeAppBin({ chipId: 13 });
  assert.throws(
    () =>
      validateReleaseBuild(
        { ...descriptor, app: { file: "app.bin", size: wrongChip.length, sha256: sha256(wrongChip) } },
        wrongChip,
      ),
    /chip_id/,
  );
});

test("syncProjectMetadata and publishReleaseDir exercise EspHub /v1 publish flow", async () => {
  const work = await mkdtemp(join(tmpdir(), "esphub-test-"));
  const projectId = randomUUID();
  const staged = new Map();
  const existingImageBytes = makeFakeWebp("existing-cover");
  const existingImageSha = sha256(existingImageBytes);
  const newImageBytes = makeFakeWebp("new-screenshot");
  const newImageSha = sha256(newImageBytes);

  const server = http.createServer(async (req, res) => {
    const chunks = [];
    for await (const chunk of req) chunks.push(chunk);
    const bodyBuf = Buffer.concat(chunks);
    const url = new URL(req.url, "http://127.0.0.1");

    if (req.method === "PUT" && url.pathname.startsWith("/r2/")) {
      const id = url.pathname.slice("/r2/".length);
      staged.set(id, {
        bytes: bodyBuf,
        contentType: req.headers["content-type"],
      });
      res.statusCode = 200;
      res.end();
      return;
    }

    assert.equal(req.headers.authorization, "Bearer ak_test_personal_key");
    res.setHeader("Content-Type", "application/json");

    if (req.method === "POST" && url.pathname === "/v1/uploads") {
      const parsed = JSON.parse(bodyBuf.toString("utf8"));
      const uploads = parsed.files.map((f) => {
        const id = randomUUID();
        return {
          id,
          method: "PUT",
          url: `http://127.0.0.1:${server.address().port}/r2/${id}`,
          headers: { "Content-Type": f.content_type, "Content-Length": String(f.size) },
          expires_at: new Date(Date.now() + 900_000).toISOString(),
        };
      });
      res.statusCode = 201;
      res.end(JSON.stringify({ uploads }));
      return;
    }

    if (req.method === "GET" && url.pathname === `/v1/projects/${projectId}`) {
      res.end(
        JSON.stringify({
          id: projectId,
          images: [{ sha256: existingImageSha, content_type: "image/webp", size: existingImageBytes.length }],
        }),
      );
      return;
    }

    if (req.method === "PUT" && url.pathname === `/v1/projects/${projectId}`) {
      const parsed = JSON.parse(bodyBuf.toString("utf8"));
      assert.equal(parsed.images.length, 2);
      assert.equal(parsed.images[0].sha256, existingImageSha);
      assert.equal(parsed.images[0].upload_id, undefined);
      assert.equal(parsed.images[1].sha256, newImageSha);
      assert.ok(staged.has(parsed.images[1].upload_id));
      res.end(JSON.stringify({ id: projectId, name: parsed.name }));
      return;
    }

    if (req.method === "POST" && url.pathname === `/v1/projects/${projectId}/releases`) {
      const parsed = JSON.parse(bodyBuf.toString("utf8"));
      const uploaded = staged.get(parsed.app.upload_id);
      assert.ok(uploaded);
      assert.equal(sha256(uploaded.bytes), parsed.app.sha256);
      assert.equal(uploaded.contentType, "application/octet-stream");
      assert.equal(uploaded.bytes.length, parsed.app.size);
      if (parsed.partitions) {
        for (const part of parsed.partitions) {
          if (part.upload_id) {
            const pUp = staged.get(part.upload_id);
            assert.ok(pUp, `missing staged upload for partition ${part.label}`);
            assert.equal(pUp.contentType, "application/octet-stream");
            assert.equal(pUp.bytes.length, part.image_size);
            assert.equal(sha256(pUp.bytes), part.sha256);
          }
        }
      }
      res.statusCode = 201;
      res.end(
        JSON.stringify({
          project_id: projectId,
          board_id: parsed.board_id,
          version: parsed.version,
          promoted: parsed.promote,
          app_slot_size: parsed.app_slot_size ?? null,
          partitions: parsed.partitions ?? [],
        }),
      );
      return;
    }

    if (req.method === "POST" && url.pathname === "/v1/projects") {
      res.statusCode = 201;
      res.end(JSON.stringify({ id: randomUUID() }));
      return;
    }

    res.statusCode = 404;
    res.end(JSON.stringify({ error: "not found" }));
  });

  await new Promise((r) => server.listen(0, "127.0.0.1", r));
  const apiUrl = `http://127.0.0.1:${server.address().port}`;

  try {
    const imgExistingPath = join(work, "cover.webp");
    const imgNewPath = join(work, "shot.webp");
    await writeFile(imgExistingPath, existingImageBytes);
    await writeFile(imgNewPath, newImageBytes);

    const synced = await syncProjectMetadata({
      project: {
        slug: "rgb-blink",
        id: projectId,
        name: "Test Project",
        description: "Test description",
        repo_path: "projects/rgb-blink",
        images: [
          {
            file: "cover.webp",
            path: imgExistingPath,
            is_cover: true,
            content_type: "image/webp",
            size: existingImageBytes.length,
            sha256: existingImageSha,
          },
          {
            file: "shot.webp",
            path: imgNewPath,
            is_cover: false,
            content_type: "image/webp",
            size: newImageBytes.length,
            sha256: newImageSha,
          },
        ],
      },
      apiUrl,
      apiKey: "ak_test_personal_key",
    });
    assert.equal(synced.id, projectId);

    const appBytes = makeFakeAppBin({ chipId: 9, elfShaHex: "12".repeat(32) });
    const distDir = join(work, "dist");
    await mkdir(distDir, { recursive: true });
    await writeFile(join(distDir, "app.bin"), appBytes);
    await writeFile(
      join(distDir, "build.json"),
      JSON.stringify({
        project_slug: "rgb-blink",
        project_id: projectId,
        board_id: "waveshare/esp32-s3-touch-lcd-1-46",
        soc: "esp32s3",
        version: "0.1.0",
        sdk_version: "8.2.0",
        idf_version: "5.5.4",
        source_revision: "f".repeat(40),
        app: {
          file: "app.bin",
          size: appBytes.length,
          sha256: sha256(appBytes),
          elf_sha256: "12".repeat(32),
        },
      }),
    );

    const release = await publishReleaseDir({
      dir: distDir,
      apiUrl,
      apiKey: "ak_test_personal_key",
      promote: true,
    });
    assert.equal(release.status, 201);
    assert.equal(release.body.version, "0.1.0");
    assert.equal(release.body.promoted, true);
    assert.equal(release.body.app_slot_size, null);
    assert.deepEqual(release.body.partitions, []);

    // Publish a release with a custom app_slot_size and raw tail partition images
    const distPartDir = join(work, "dist-partitions");
    await mkdir(join(distPartDir, "partitions"), { recursive: true });
    const modelBytes = Buffer.alloc(1024, 0xaa);
    const storageBytes = Buffer.alloc(2048, 0xbb);
    await writeFile(join(distPartDir, "app.bin"), appBytes);
    await writeFile(join(distPartDir, "partitions", "model.bin"), modelBytes);
    await writeFile(join(distPartDir, "partitions", "storage.bin"), storageBytes);
    const partBuild = {
      project_slug: "rgb-blink",
      project_id: projectId,
      board_id: "waveshare/esp32-s3-touch-lcd-1-46",
      soc: "esp32s3",
      version: "0.2.0",
      sdk_version: "8.2.0",
      idf_version: "5.5.4",
      source_revision: "f".repeat(40),
      app_slot_size: 7602176,
      app: {
        file: "app.bin",
        size: appBytes.length,
        sha256: sha256(appBytes),
        elf_sha256: "12".repeat(32),
      },
      partitions: [
        {
          label: "model",
          type: 1,
          subtype: 0x82,
          size: 3276800,
          file: "partitions/model.bin",
          image_size: modelBytes.length,
          sha256: sha256(modelBytes),
        },
        {
          label: "storage",
          type: 1,
          subtype: 0x83,
          size: 3072000,
          file: "partitions/storage.bin",
          image_size: storageBytes.length,
          sha256: sha256(storageBytes),
        },
        { label: "data", type: 1, subtype: 0x83, size: 65536 },
      ],
    };
    await writeFile(join(distPartDir, "build.json"), JSON.stringify(partBuild));
    const partRelease = await publishReleaseDir({
      dir: distPartDir,
      apiUrl,
      apiKey: "ak_test_personal_key",
      promote: true,
    });
    assert.equal(partRelease.status, 201);
    assert.equal(partRelease.body.app_slot_size, 7602176);
    assert.deepEqual(
      partRelease.body.partitions.map((p) => [p.label, p.subtype, p.size, p.image_size ?? null]),
      [
        ["model", 0x82, 3276800, 1024],
        ["storage", 0x83, 3072000, 2048],
        ["data", 0x83, 65536, null],
      ],
    );
    assert.equal(partRelease.body.partitions[2].upload_id, undefined);

    // Tampered partition image must be rejected before any upload
    await writeFile(join(distPartDir, "partitions", "model.bin"), Buffer.alloc(1024, 0xcc));
    await assert.rejects(
      publishReleaseDir({ dir: distPartDir, apiUrl, apiKey: "ak_test_personal_key", promote: true }),
      /does not match image_size or sha256/,
    );

    const tmpRepo = join(work, "repo");
    await mkdir(join(tmpRepo, "projects", "demo"), { recursive: true });
    await writeFile(join(tmpRepo, "sdk.version"), "v8.2.0\n");
    await writeFile(join(tmpRepo, "projects", "demo", "main.cpp"), "void app_main() {}\n");
    await writeFile(
      join(tmpRepo, "projects", "demo", "project.json"),
      JSON.stringify({ name: "Demo", description: "Test", boards: ["waveshare/esp32-s3-touch-lcd-1-46"] }),
    );
    const created = await registerMissingProjects({
      root: tmpRepo,
      apiUrl,
      apiKey: "ak_test_personal_key",
    });
    assert.equal(created.length, 1);
    assert.equal(created[0].slug, "demo");
  } finally {
    server.close();
    await rm(work, { recursive: true, force: true });
  }
});
