# Session 62 (review62): the launcher's About page Help and support card. Its links are the project's own repository (the
# one UpdatePolicy checks for updates) and its issues, its Discord tile copies the owner's name, and every launcher control
# its words send the player to is there by that name (the Logs page's "Save the logs").
# Usage: python -I tools/test_support_card.py     Exit 0 when every check holds.
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
bad = 0


def ok(good, what):
    global bad
    bad += not good
    print(("ok    " if good else "FAIL: ") + what)


def main():
    java = next((ROOT / "src/java").rglob("LauncherActivity.java")).read_text(encoding="utf8")
    policy = next((ROOT / "src/java").rglob("UpdatePolicy.java")).read_text(encoding="utf8")
    repo = re.search(r'REPOSITORY = "([^"]+)"', policy)
    ok(repo is not None and repo.group(1).count("/") == 1, "UpdatePolicy.REPOSITORY is owner/name")
    ok('PROJECT_URL = "https://github.com/" + UpdatePolicy.REPOSITORY;' in java, "the card's GitHub link is the update repository")
    ok('ISSUES_URL = PROJECT_URL + "/issues";' in java, "the card's issues link")
    ok('DISCORD_NAME = "MeWhenINameMyself";' in java, "the owner's Discord name")
    start = java.find('help.addView(title("Help and support"));')
    end = java.find("page.addView(help);", start)
    ok(start >= 0 and end > start, "the Help and support card is on a page")
    card = java[start:end]
    ok("linkTile(" in card and "PROJECT_URL)" in card and "ISSUES_URL)" in card, "both GitHub tiles open their links")
    ok('copy("Discord", DISCORD_NAME)' in card, "the Discord tile copies the name")
    words = "".join(re.findall(r'"([^"]*)"', card))
    tabs = re.search(r"TABS = \{([^}]*)\}", java)
    tab_names = re.findall(r'"([^"]+)"', tabs.group(1)) if tabs else []
    # what the words name as a launcher place: "<tab> > <card title>"
    named = re.findall(r"from ([A-Z][\w' ]*?) > ([A-Z][\w' ]*?)\)", words)
    ok(bool(named), "the card says where the log is saved (a page > a card)")
    for tab, title in named:
        ok(tab in tab_names, f"the page it names, {tab!r}, is a launcher tab")
        ok(f'title("{title}")' in java, f"the card it names, {title!r}, is a card on the launcher")
    ok("Save log" not in words, "no control called \"Save log\" (the Logs page's card is \"Save the logs\")")
    print(f"test_support_card: {bad} failed")
    sys.exit(1 if bad else 0)


if __name__ == "__main__":
    main()
