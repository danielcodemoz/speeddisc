# Friendly URLs — SpeedDisc (publication prerequisite)

## Verified current behaviour (1 Dec 2026)
The live homepage PT/EN and the existing public guide/commands HTML pages work. Clean paths `/comandos?lang=pt`, `/guias/arranque-lento`, and `/en/guides/slow-startup` return **200 with the homepage title**, not their correct pages. A 200 alone is not proof of success. This branch updates public navigation, canonical and hreflang metadata, sitemap, and the generator, while leaving the original physical HTML files intact.

## Server prerequisite — exact allowlist, not executed by this PR
Before merging/deploying these link changes, an authorized administrator must back up the SpeedDisc vhost configuration, add these locations **inside the existing HTTPS SpeedDisc server block** (the existing document root remains unchanged), validate nginx and reload only if valid. The `break` rewrite is internal and retains the query string. Do not change the global fallback, downloads, static assets, or other vhosts. If an exact location already exists, review it before editing rather than duplicating it.

```nginx
location = /comandos { rewrite ^ /comandos.html break; }
location = /en/guides/disk-full { rewrite ^ /en/guides/disk-full.html break; }
location = /en/guides/printer-not-printing { rewrite ^ /en/guides/printer-not-printing.html break; }
location = /en/guides/school-pc-preparation { rewrite ^ /en/guides/school-pc-preparation.html break; }
location = /en/guides/slow-startup { rewrite ^ /en/guides/slow-startup.html break; }
location = /en/guides/wifi-no-internet { rewrite ^ /en/guides/wifi-no-internet.html break; }
location = /guias/arranque-lento { rewrite ^ /guias/arranque-lento.html break; }
location = /guias/disco-cheio { rewrite ^ /guias/disco-cheio.html break; }
location = /guias/impressora-nao-imprime { rewrite ^ /guias/impressora-nao-imprime.html break; }
location = /guias/preparar-pc-escolar { rewrite ^ /guias/preparar-pc-escolar.html break; }
location = /guias/wifi-sem-internet { rewrite ^ /guias/wifi-sem-internet.html break; }
```

Verify all eleven exact aliases return the correct distinct page title/content, PT/EN switching, query strings (e.g. `?lang=en`) and normal assets. Verify old HTML URLs still return their corresponding page; after this check and owner approval, optional exact redirects can make old bookmarks canonical without removing files:

```nginx
location = /comandos.html { return 308 /comandos$is_args$args; }
location = /en/guides/disk-full.html { return 308 /en/guides/disk-full$is_args$args; }
location = /en/guides/printer-not-printing.html { return 308 /en/guides/printer-not-printing$is_args$args; }
location = /en/guides/school-pc-preparation.html { return 308 /en/guides/school-pc-preparation$is_args$args; }
location = /en/guides/slow-startup.html { return 308 /en/guides/slow-startup$is_args$args; }
location = /en/guides/wifi-no-internet.html { return 308 /en/guides/wifi-no-internet$is_args$args; }
location = /guias/arranque-lento.html { return 308 /guias/arranque-lento$is_args$args; }
location = /guias/disco-cheio.html { return 308 /guias/disco-cheio$is_args$args; }
location = /guias/impressora-nao-imprime.html { return 308 /guias/impressora-nao-imprime$is_args$args; }
location = /guias/preparar-pc-escolar.html { return 308 /guias/preparar-pc-escolar$is_args$args; }
location = /guias/wifi-sem-internet.html { return 308 /guias/wifi-sem-internet$is_args$args; }
```

No blanket extension rewrite, no changes to installer, `.cmd`, `.json`, release verification, external links or report filenames. Never merge while the aliases still serve the homepage. Rollback: restore the previous vhost config backup, validate/reload, revert this PR if needed.

## Local test
Run `python site/_source/test-static.py` from the checkout. It maps only the eleven exact routes to original HTML files, checks local links/anchors/assets, canonical/sitemap alignment, existing release and unchanged command templates. This is **local route/source validation**, not a substitute for the server checks above. A separate live comparison of titles is mandatory.
