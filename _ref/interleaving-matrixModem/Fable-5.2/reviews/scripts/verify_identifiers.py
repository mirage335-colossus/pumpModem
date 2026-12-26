#!/usr/bin/env python3
"""Check every DOI and arXiv identifier cited in the interleaving research notes.

Adapted from _ref/satellite/Fable-5.2/reviews/scripts/verify_identifiers.py.

For each DOI found in the Markdown files under
_ref/interleaving-matrixModem/Fable-5.2 the script asks Crossref for the
registered title; if Crossref does not know the DOI it asks the doi.org handle
service whether the DOI exists at all (DOIs registered with other agencies,
such as DataCite or mEDRA, are not in Crossref). For each arXiv identifier it
asks the arXiv API for the title.

The registered title is printed beside the files that cite the identifier so
that a reader can compare it with the citation. Existence does not prove that
the citation describes the paper correctly; that comparison is by eye.

Only the identifiers themselves are sent. No contact address is sent.

Results that settle an identifier (found, or definitely absent) are kept in
verify_identifiers.cache.json so that a later run only asks about identifiers
it has not settled; delete that file to check everything afresh. Network
errors and rate-limit refusals are retried and never cached.

Run:  python3 -I verify_identifiers.py > verify_identifiers.out.txt
"""
import glob
import json
import os
import re
import sys
import time
import urllib.error
import urllib.parse
import urllib.request

HERE = os.path.dirname(os.path.abspath(__file__))
NOTES = os.path.normpath(os.path.join(HERE, "..", ".."))
DOI = re.compile(r"(?<![0-9.])10\.\d{4,9}/[^\s\"<>\]]+")
ARXIV = re.compile(r"arxiv(?:\.org/abs/|:\s*)(\d{4}\.\d{4,5})", re.I)
AGENT = {"User-Agent": "research-note-identifier-check/1.0"}


CACHE = os.path.join(HERE, "verify_identifiers.cache.json")


def clean(doi):
    # A Crossref query URL can carry several DOIs as "doi:A,doi:B&select=...";
    # the pattern matches the first, so cut it where the next one starts.
    doi = re.split(r",doi:|&", doi)[0]
    doi = doi.rstrip(".,;:*_'`")
    # Drop a closing bracket that belongs to the surrounding Markdown, but keep
    # balanced parentheses, which old Elsevier DOIs contain.
    while doi.endswith(")") and doi.count(")") > doi.count("("):
        doi = doi[:-1].rstrip(".,;:*_'`")
    return doi


def get(url):
    request = urllib.request.Request(url, headers=AGENT)
    with urllib.request.urlopen(request, timeout=40) as response:
        return response.read().decode("utf-8", "replace")


def check_doi(doi):
    quoted = urllib.parse.quote(doi, safe="/()")
    try:
        message = json.loads(get("https://api.crossref.org/works/" + quoted))["message"]
        title = " ".join(message.get("title") or ["(no title)"])
        year = (message.get("issued", {}).get("date-parts") or [[None]])[0][0]
        container = " ".join(message.get("container-title") or [])
        return "crossref", f"{title} | {container} | {year}"
    except urllib.error.HTTPError as error:
        if error.code != 404:
            return "error", f"Crossref HTTP {error.code}"
    except Exception as error:  # network trouble: report, do not guess
        return "error", f"Crossref: {error}"
    try:
        body = json.loads(get("https://doi.org/api/handles/" + quoted))
        if body.get("responseCode") == 1:
            target = next((value["data"]["value"] for value in body.get("values", [])
                           if value.get("type") == "URL"), "")
            return "handle-only", target
        return "NOT FOUND", f"handle response {body.get('responseCode')}"
    except urllib.error.HTTPError as error:
        return ("NOT FOUND" if error.code == 404 else "error"), f"doi.org HTTP {error.code}"
    except Exception as error:
        return "error", f"doi.org: {error}"


def check_arxiv(identifier):
    error = None
    for attempt in range(4):
        try:
            body = get("https://export.arxiv.org/api/query?id_list=" + identifier)
            titles = re.findall(r"<title>(.*?)</title>", body, re.S)
            if len(titles) >= 2 and "Error" not in titles[1]:
                return "arxiv", " ".join(titles[1].split())
            return "NOT FOUND", ""
        except Exception as caught:  # the arXiv API refuses bursts with HTTP 429
            error = caught
            time.sleep(8.0 * (attempt + 1))
    return "error", str(error)


def main():
    cited = {}
    for path in sorted(glob.glob(os.path.join(NOTES, "**", "*.md"), recursive=True)):
        text = open(path, encoding="utf-8").read()
        name = os.path.relpath(path, NOTES)
        for match in DOI.findall(text):
            cited.setdefault(("doi", clean(match)), set()).add(name)
        for match in ARXIV.findall(text):
            cited.setdefault(("arxiv", match), set()).add(name)
    try:
        cache = json.load(open(CACHE, encoding="utf-8"))
    except (OSError, ValueError):
        cache = {}
    counts = {}
    print(f"# Identifier check, {time.strftime('%Y-%m-%d %H:%M UTC', time.gmtime())}")
    print(f"# {len(cited)} distinct identifiers in {NOTES}\n")
    for (kind, identifier), files in sorted(cited.items()):
        key = f"{kind}:{identifier}"
        if key in cache:
            status, detail = cache[key]
        else:
            status, detail = check_doi(identifier) if kind == "doi" else check_arxiv(identifier)
            if status != "error":
                cache[key] = [status, detail]
                with open(CACHE, "w", encoding="utf-8") as handle:
                    json.dump(cache, handle, indent=1, sort_keys=True)
            time.sleep(3.0 if kind == "arxiv" else 1.0)
        counts[status] = counts.get(status, 0) + 1
        print(f"{status:12s} {kind}:{identifier}\n             {detail}\n             cited in: {', '.join(sorted(files))}")
        sys.stdout.flush()
    print("\n# Summary: " + ", ".join(f"{count} {status}" for status, count in sorted(counts.items())))


if __name__ == "__main__":
    main()
