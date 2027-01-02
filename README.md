# Workflows

Reusable GitHub Actions workflows shared by every repository in the intisy, intisy-ai and Slimefun5 fleets.

## How a repository uses this

Every consumer repository's `.github/workflows/*.yml` is a thin caller. A file that carries
`runs-on` or `steps` holds logic that belongs here instead.

```yaml
name: Generate README
on:
  release:
    types: [published]
permissions:
  contents: write
jobs:
  readme:
    uses: intisy/workflows/.github/workflows/readme.yml@main
    with:
      repository: ${{ github.repository }}
    secrets:
      envPAT: ${{ secrets.PAT }}
```

More caller templates live in [`.examples`](.examples).

## Generated READMEs

`readme.yml` renders `README.md` from two files a repository keeps on its development branch:
`.github/docs-config.yml` for the settings and `CONTENT.md` for its own prose. Nothing about a
README is hand-written, and the README only ever lands on the default branch.

`kind` picks the section set. Without it the generator reads the checkout: a
`src/main/resources/plugin.yml` means `addon`, a Gradle or Maven build means `java-library`, a
`package.json` means `npm-package`, anything else is `generic`.

| kind | sections |
| --- | --- |
| `addon` | logo, title, badges, description, requirements, content, developer-api, wiki, discord, license-prose |
| `gradle-plugin` | title, releases, about, plugin-usage, content, license-badge |
| `java-library` | title, releases, about, library-usage-private, library-usage-public, modules, content, license-badge |
| `npm-package` | title, badges, description, npm-install, content, license-badge |
| `generic` | logo, title, badges, description, content, license-badge |

A `sections:` list replaces the kind's order outright and a `badges:` list replaces its badge set
(`build`, `downloads`, `followers`, `stars`, `bstats`, `license`, `release`, `npm-version`,
`npm-downloads`). A section whose source is missing renders nothing, so a repository without a
LICENSE, a description, a release or a `CONTENT.md` never grows an empty heading.

Values the generator can read for itself are not settings: the title and description come from
`gradle.properties` or `package.json`, the Maven group from `artifact_group`, the licence from the
LICENSE file or the `package.json` SPDX id, the module list from the release's classifier assets,
and the offline version from `artifact_version` or the `package.json` version.

### From `naula ci`

`shared/readme.json` offers the same generator to a repository whose jobs stand in `ci.json`. It renders from the files
alone and asks no host, so a badge or a release that only GitHub knows is left out:

```json
"readme": {
  "on": { "push": ["development"] },
  "needs": ["promote"],
  "use": "readme",
  "with": { "repository": "owner/name" }
}
```

### Placeholders

`CONTENT.md` and every prose setting take `{{ placeholder }}` substitutions, so a long
`CONTENT.md` still tracks the release it documents instead of freezing at whatever was true the
day it was written:

```groovy
githubImplementation "{{ org }}:{{ artifact }}:{{ tag }}"
```

`${{ github.repository }}` is left alone, because a GitHub Actions expression is not a
placeholder, and a leading backslash escapes one. A placeholder the repository cannot resolve
stays visible in the rendered README and is reported on stderr, never silently emptied.

Every setting in `docs-config.yml` is a placeholder under its own name (`{{ java }}`,
`{{ paper }}`, `{{ discord }}` and so on), alongside these derived values:

| placeholder | value |
| --- | --- |
| `org`, `repo`, `repository` | owner, name, and `owner/name` |
| `repo_url`, `releases_url`, `release_url` | the repository, its releases page, this release |
| `tag`, `version` | the release tag, and the tag without a leading `v` |
| `release_date` | the release's publication date, `YYYY-MM-DD` |
| `default_branch` | the branch the README is generated on |
| `kind` | the resolved kind |
| `title`, `description` | as rendered in the README |
| `license`, `license_slug` | the licence name and its shields.io slug |
| `artifact`, `group`, `plugin_id` | the published coordinates |
| `modules`, `module_count` | the release's module classifiers |
| `package_name`, `package_version`, `package_bin`, `dependencies` | from `package.json` |

`python3 .github/scripts/generate-readme.py --repository owner/name --offline --placeholders`
prints the whole table with the current repository's values in it.

The generator is TypeScript that Node runs directly, with no build step and no dependency.
Its own tests run offline, with no network: `npm test`.

## Regenerating a file that is not a README

`regenerate.yml` runs a repository's own generator and commits what it wrote, for a generated file
`readme.yml` cannot produce. It is deliberately not a generalisation of `readme.yml`: that workflow
hardcodes `README.md` in its commit step and thirteen repositories call it, so widening it would
reach all of them to serve one.

```yaml
jobs:
  regenerate:
    uses: intisy/workflows/.github/workflows/regenerate.yml@main
    with:
      branch: development
      command: npm run generate
      paths: plugins.json
      skip_if_only: generatedAt
    secrets:
      envPAT: ${{ secrets.PAT }}
```

The `command` is the repository's own, because that is where the logic already lives. **The
promotion is not here**: `promote.yml` does it after the caller's tests, and `regenerate.yml` publishes
a `committed` output so a caller can gate it on something having changed.

**`skip_if_only` is the input the design turns on.** A generator that stamps its own run into its
output changes its file on every run, so a scheduled job committing whatever it wrote would commit
every night forever, and each commit would start CI in a repository where every push does. When
every changed line carries this text, the change is that stamp and nothing else, the paths are put
back and nothing is committed. A file whose only change is its `"generatedAt"` line is the measured
case; empty compares nothing and commits any change.

What it reports a change for deliberately: an added, deleted or renamed path, whatever its lines
say, and a binary file, which reports a modification and no comparable lines at all.

## Testing inside the repository's own image

`container-test.yml` builds the image a repository defines in its own Dockerfile and runs one
command in it with the checkout at `/work`. It exists for builds whose tools no runner image has,
such as a MinGW-w64 cross compiler, musl or wine, and it keeps those tools in the repository that
needs them rather than in this one. The command is the repository's own script, so the logic stays
there; `.examples/cmake/container-test.yml` is the caller.

## A changed program gets a new number

An installer refuses other files under a number it already holds, so a program that changed and kept its number makes a
release that nobody can install. `released-numbers.yml` finds that at the push, not at the release.

```yaml
jobs:
  numbers:
    uses: intisy/workflows/.github/workflows/released-numbers.yml@<commit>
    with:
      commit: <the same commit>
```

A repository whose jobs stand in `ci.json` takes `shared/released-numbers.json` instead, as a job with `"history": true`
and `"use"`.

The promotion names it under `needs`. The repo holds a `released.txt` that says what its last release holds:

```text
program host 0.4.0 <the 40 digits of its commit> host/CMakeLists.txt set(HOST_VERSION
program guest - - guest.json "version":

without * test
without host siblings/unused
```

| line | says |
| --- | --- |
| `program <id> <number> <commit> <file> <text>` | what was released from which commit, and that the number now stands in that file, behind that text at the start of a line. `-` twice for a program no release holds yet |
| `retired <id> <number>` | the program stands in no release any more, and this was its last number. It takes the place of the `program` line in the change that removes the program. One that comes back needs a higher number |
| `without <id> <path>` | the program is built without this file, folder or pinned checkout. `*` for every program above |

A number above the released one passes, one below it does not, and the same one passes only while nothing changed: no
file, no file mode and no checkout that `repo.json` pins. A program is taken to be built from everything that no
`without` takes out, so a new folder counts before anybody thinks of it, and a number may rise without need. Each line
of the output repeats what a program is built without. The number of another program in the same file does not count, so
a program that has that number built in is not asked for its own. What the check cannot see is a wrong `without`, a tool
of the runner that changed, and a build flag given by hand: whoever changes such a flag raises the numbers.

One command does the same for the last commit of a checkout:

```sh
cmake -DREPOSITORY=<checkout> -P .github/actions/released-numbers/check.cmake
```

A release adds two more to it:

```sh
cmake -DBEFORE=<last release> "-DREPOSITORIES=<checkout>;<checkout>" -DVERDICTS=<file> -P .../check.cmake
cmake -DAFTER=<release> -DVERDICTS=<file> -P .../check.cmake
```

`BEFORE` takes every checkout the release is made from. Each release is a file with a line `<id> <number>` for each
program it holds. Both refuse a checkout with files its last commit does not have, unless git ignores them.

- `BEFORE` stands before the build. It also refuses when the last release and the records do not say the same, as nobody
  recorded that release then, and a program that no record names. What it calls `kept` is taken from the last release
  and not built again. `VERDICTS` gets what it prints, with the commit of each checkout.
- `AFTER` stands behind the finished release. It refuses one that holds another number than its checkout or not every
  program, and a checkout that is no longer at the commit `BEFORE` named, and else writes the number and commit of each
  `raised` program into its `released.txt`, which is then committed. Installing the release somewhere changes nothing
  here. When it could write only some of the records, restore those before it runs again.

## Keeping a core repo neutral

`neutral-core.yml` refuses a change that brings something of one company, application, format or plugin into a core
repo. It compares with the repo's own `main`: each name is counted over the files that changed, paths, comments and
tests included, and none may stand more often than before. So a file may be moved or split, and what leaves `main` does
not come back.

```yaml
jobs:
  neutral:
    uses: intisy/workflows/.github/workflows/neutral-core.yml@<commit>
    with:
      commit: <the same commit>

  promote:
    needs: [test, neutral]
    uses: intisy/workflows/.github/workflows/promote.yml@main
    with:
      neutral: true
    permissions:
      contents: write
      statuses: write
```

A README job takes the same `neutral: true` and permissions. Both then check the commit they make themselves, mark it
as the job `neutral` would, and only then push it to `main`, which takes no commit without that mark.

The pin holds the program. What decides is read from `main` at each run, out of `.github/actions/neutral-core`:

| file | holds |
| --- | --- |
| `names.txt` | the names. A new one is one line; no core repo needs a commit for it, since what its `main` holds is no finding |
| `layers.txt` | which repo stands on which, where a core repo offers something, and the repos of the core orgs that are no core repo |
| `users.txt` | which application each repo serves that a list names as a user, or that it serves none |
| `answers.txt` | who uses what is offered anew, two files that name it in repos that serve different things; and a raise somebody allowed, with its reason, in the whole repo or in some files |
| `through.txt` | what a core repo's own file calls for a function it gives, and the two users of that function |
| `totals.txt` | what each core repo's `main` held last, written by the daily run and never by hand |

`repo.json` is read as `neutral.yml` reads it, see below: by ids, a url only in the `at` beside one, no letter as an escape.

What a core repo offers are the functions and tables of its C headers, the contracts of a text (a file ending
`.contracts`, or one whose first line is `weivel-contracts <number>`) with their operations, members and entries, and
the contracts `library.json` lists, those made at run time included. The whole of it is compared with what `main`
offers:

- A header described in a text, a file moved, or something renamed offers nothing anew. Renamed is what has the very
  same parts as one that is gone, or for a contract the same table or description. Rename first and widen after.
- A new contract is answered once for all its tables, a new table once for all its operations. An id in `library.json`
  answers for the table its `description` is named after. What a known table, struct, enum or contract gets more is
  asked for one by one.
- An answer for an operation, member or entry names files that hold its own name and that of what it stands in, or of
  the contract the answer tells with `of`, in any spelling of capitals and underscores. Where two files of a user hold one
  of the two each, the line names both, `<file>+<file>`.
- A new `release_...` of a table needs no answer of its own when it is the one release of what an operation beside it hands
  out that has an answer: a binding calls it for whoever uses that one, so no file of theirs names it. In a header it
  answers nothing and takes the context and one pointer to a type the library declares, which that operation answers or
  fills in. In a text of contracts it answers nothing and takes the context and the very thing that operation names it for.
  **What this lets in**: a header does not say whether a struct behind a pointer that is not `const` is filled in or only
  read, so a new release of a struct passes also where a used operation merely takes that struct so.
- The function a contract's text names right below it as `answered-by` needs no answer of its own when that contract has
  one, in `answers.txt` or in `through.txt`: a host finds the function by that line, so no file of a user names it. It is
  declared as `const void *name(void);`, a macro in capitals before it or none, and in no other way. A contract that
  names two, or that two texts tell with different ones, answers for neither.
  **What this lets in**: the check does not look at what the function answers, so an unrelated one of that very shape
  passes when the text of a used contract names it.
- An offer that only a file of the core repo itself calls, on behalf of a function others call, is answered in
  `through.txt`: the offer, that `.c` file, the function, and two files that name the function, in two other repos that
  serve different things. The check looks in the checkout whether the file, which is none of a test, holds the function's
  body, whether the function or one of the file it comes to names the offer, and whether a header `through.txt` calls
  `given` declares it. Comments and `#if 0` do not count. It says which of these is not so, and refuses the offer then.
  It is one step only: a user in the core repo itself is refused.
- A contract of a text is named there by a string literal that is exactly its id and, alone, an argument of a call. The
  called name and those of the calls around it are no macro the file defines. Refused though right are an id in a
  constant, a table or a `#define` of the file, and one put together of two literals: write it out in the call.
- Two users count as two only when `users.txt` says of both repos what they serve and that is not the same. The names in
  their own names count beside it, and one application goes by several, its vendor's included. A repo that stands in no
  line there is refused as a user until somebody writes one, and `nothing` needs its reason as `allow` does.
- A user at a feature branch counts until that branch is in the `development` of its repo. The look for the users refuses
  the line then, until it names `development`, `main` or no ref.
- A line about a repo that `layers.txt` does not list as a core repo is refused as the lists are read, and so is a repo or
  a branch whose name holds anything but letters, digits and `. _ / -`.
- A header is `given` when two files of two other repos include it. The job that looks for the users an answer names looks
  for that as well, since a checkout alone does not tell what others include.

**What it does not see**, so a review has to:

- A branch inside such a function that only one application takes. The check reads names, not what a program does.
- A new function in `program/` of `spisor/library` that only one loader uses: it passes with no line at all, as `program/`
  lies outside of `include/`, also in a header that is `given`. Only what it needs anew from `include/` is asked for, and
  there a line that names another function, or the same loader twice, is refused.
- A mention that does nothing, such as `(void)helper;` or a call under `if (0)`. It counts as a use, in the core repo's
  own file as in that of a user.
- A contract whose id a function only hands to an error text or to a macro of a header, or in a call that never runs:
  behind `if (0)`, in `sizeof *call("id")`, in an attribute, or behind a macro of the file that takes no parentheses and
  does not stand right in front of the call. It counts as a use too.
- What `users.txt` says wrongly of a repo.

Texts in folders named `test`, `tests`, `testing`, `vectors` or `proof` offer nothing.

One command judges a checkout, uncommitted files included:

```sh
cmake -DREPOSITORY=<checkout> -P .github/actions/neutral-core/check.cmake
```

`self-neutral-core.yml` judges `development` and `main` of every core repo each day, whatever their own workflows say,
refuses a public repo of the core orgs that `layers.txt` does not list, and compares with the totals of the day before,
so a rewritten history shows. A second job, which may only read, looks each day for what outlived its use: it refuses an
answer whose user no longer names the offer, and one whose offer or way through stands neither on `development` nor on
`main` of the core repo nor on a branch `through.txt` calls `awaited`, which is for one that has not landed. An `awaited`
line is refused in turn once the answers are true without it.

### The rulesets of a core repo

`.github/rulesets` holds the two rulesets each core repo carries. `core-development` lets a push through only when its
last commit already has a green `neutral / neutral`, so a change is pushed to its feature branch first and lands by
fast-forward once that is green. `core-main` asks the same of `main`, where the promotion marks its own commits. No
other check is asked, no pull request, both refuse a force push and a deletion, and nobody is exempt, the owner
included. A run started by hand does not count for GitHub, only one from a push.

They are set after the repo's `test.yml` calls the check and promotes with `neutral: true`: before that every push is
refused.

```sh
gh api -X POST repos/<owner>/<repo>/rulesets --input .github/rulesets/core-development.json
gh api -X POST repos/<owner>/<repo>/rulesets --input .github/rulesets/core-main.json
```

**In an emergency** the owner turns one off, pushes, and turns it on again in the same sitting. GitHub keeps every push
and what the rules said of it under the repo's `Settings`, `Rules`, `Insights`.

```sh
gh api repos/<owner>/<repo>/rulesets -q '.[] | "\(.id) \(.name) \(.enforcement)"'
gh api -X PUT repos/<owner>/<repo>/rulesets/<id> -f enforcement=disabled
gh api -X PUT repos/<owner>/<repo>/rulesets/<id> -f enforcement=active
```

## Asking the users who uses a part of a core repo

`neutral.yml` is the check that takes the place of `neutral-core.yml`. It counts names the same way and asks the same of what
is offered anew, but it holds no list of its own: the names stand in a repo of yours, and who uses a part stands in the
repos that use it.

### Setting it up

1. A public repo holds `names.txt` and `layers.txt` on its `main`.
2. The variable `NEUTRAL_NAMES` of each organization with a core repo names that repo, as `<owner>/<repo>`. The run prints it
   as a notice. A change from a fork gets no variable and does not pass: a maintainer reads it and pushes its branch.
3. Each core repo calls the check, and promotes with it:

```yaml
jobs:
  neutral:
    uses: intisy/workflows/.github/workflows/neutral.yml@<commit>
    with:
      commit: <the same commit>

  promote:
    needs: [test, neutral]
    uses: intisy/workflows/.github/workflows/promote.yml@main
    with:
      neutral: true
      neutral_check: neutral
    permissions:
      contents: write
      statuses: write
```

A repository whose jobs stand in `ci.json` takes `shared/neutral.json` instead, as a job with `"history": true`,
`"login": "read"` and `"use"`. It needs the variable `NEUTRAL_NAMES` of the organization as well. The job that promotes, and each that commits a file to `main`, names it under
`marks`, since a core repo's `main` takes no commit without that check.

A README job takes the same two inputs.

4. The repo of the names calls the run of each day, which judges `development` and
`main` of the core repos it names and the `uses.txt` of every repo:

```yaml
on:
  workflow_dispatch:
  schedule:
    - cron: '23 4 * * *'

jobs:
  neutral:
    uses: intisy/workflows/.github/workflows/neutral-daily.yml@<commit>
    with:
      commit: <the same commit>
      cores: <owner>/<core repo> <owner>/<another one>
```

| file | its lines |
| --- | --- |
| `names.txt` | `<layer> letters\|words <name> [unless <word>...]`; `same <application> [<name>...]`, an application and the other names it has, each name in one such line only |
| `layers.txt` | `layer <name>`, the lowest first; `repo <layer> git:<first commit> <owner>/<repo> [core]`; `functions` and `members <core repo> <start of a path>`; `outside <owner>/<repo>`; `look <organization>`, whose public repos are asked what they use, archived ones and forks left out |

There is no other line, so nothing in them allows an exception. A file that is missing or holds a line of another form
makes every core repo red until it is mended.

### Saying that a repo uses a part

The repo writes `.github/uses.txt` on its `development`, or on its `main` where it has no `development`:

```
serves <application>...
used <part> <file>[+<file>] [of <contract>] [at <branch>]
used <header>:<function> <file>[+<file>] [at <branch>]
```

- `serves` stands once and tells whom the repo serves, by the first name of a `same` line in `names.txt`, a blank in it
  written as `-`. A new application is one added line there, `same <application>`, once its name is among those the file
  lists. `serves nothing` is for a core repo.
- `<part>` is written as the refusal prints it: a function, a contract's id, `table.operation`, `struct.member`.
- `<file>` names the part in its code, a comment does not count. A function or a table is named in any spelling of
  capitals and underscores, or by a string that is nothing else; a contract by a string that is exactly its id. An operation or
  member is named together with its table or struct, in the same file or in the second one, or with
  the contract `of` tells, which counts only where a text says that this contract offers the part.
- `at` tells the branch that uses it until that has landed. The run of each day refuses the line once it has.
- One line that cannot be read makes the whole file count for nothing, and the refusal says which repo and why.

**A new part passes** when two different repos, neither of them the core repo, use it and serve different things: not one
application in common, those named in a repo's own name and in the path of its file included. Two that serve nothing are never
two. Every core repo of an organization `look` names has to be in GitHub's listing under the name `layers.txt` gives it.

Without two users of its own a part passes in these cases alone, and the run prints for each new part which one it was:

| part | when |
| --- | --- |
| the function that answers a contract's table | the text names it right below the contract as `answered-by`, it is declared as `const void *name(void);`, and the contract passes by its users |
| a `release_...` | it is the one release of what an operation beside it hands out that passes by its users |
| the same | it is the one release in its table of a type a struct's member points to, that member passes by its users, and the headers declare the type without telling what is in it |
| the count of a list | it is a `size_t` right behind a pointer that has its name in the singular with `_count`, or the size a text names as the count, and the list passes by its users |
| what only the core repo calls | a function in a `.c` file of the core repo names it, itself or through functions of that file, and two different repos say with a line of the second form that they include the header that declares the function and name that function. The header stands in the folder of the `.c` file, outside of `include/` and of what `functions` lists. A name that only `sizeof` reads or a variable of the function has does not count. A contract is named by its id as the argument of a call |

For the last one the two repos write the header as they include it, the function they call, and both files where one
includes the header and another names the function: `used program/frame.h:frame_open src/frame.h+src/main.c`. Each function
has a line of its own. The run of each day asks that the header declares it on `development` or `main`, and that the files
still include the one and name the other.

Nobody is asked for what is new inside of something new, as the tables of a new contract, and the run prints what that was.
The first text of a contract `library.json` had already is nothing new: each table, struct, enum and function it tells that
no header offered before is asked for. The run prints a notice too for a core repo without a `functions` or `members` line,
whose headers nobody is asked for.

**A contract another core repo offers** is answered and not offered by a repo whose `library.json` serves it, so nobody is
asked for it a second time. That holds where all of this does, and the run prints which repo offers it, or why it does not count:

- `library.json` states the id under `services` and nowhere else, with one `revision`, a number;
- `dependencies` in `repo.json` pins another core repo of `layers.txt`, once, by its `id` and a whole `commit`;
- the `development` or the `main` of that repo holds the commit. The repo is fetched by its name in `layers.txt`, so a fork is
  not looked at;
- exactly one text of contracts there tells of the id, at that revision. Another `library.json` does not count, nor a text in
  a folder of tests;
- the tip of that branch tells the contract in the same words still, since only a tip was judged;
- no text of the serving repo tells of the id, not even one in a folder of tests.

An id `main` only answers is judged as if it were new when its revision or a text changes, or when the pin that answered it
is gone or moved, whatever became of that repo since. Another pin may move, and the other repo may go on, without making this
one red. Where nobody can fetch what the old pin told, the change is refused, so a pinned repo or commit that is gone for good
keeps a repo whose ids have no text from moving that pin. Take the pin of a repo out before its line in `layers.txt`, since a
pin without a line may have answered anything.

A `repo.json` that writes a letter as an escape (`\u0067`) is refused, as a second pin could hide behind it.

It names another repo by `"id": "git:<first commit>"`, by which its layer is told. A `"url"` may stand only in the list `at`
beside such an id; anywhere else, or beside an id of another kind, it is refused, and so is a file that is no JSON or
writes a member twice. Whether the url leads to the repo of that id is not looked at here.

Every member named `id` below the file's own is read as such an id. So no project and no org below may be named `id`,
`access` may hold no `id` of its own, and a dependency on a `local:` repo is refused even without a url.

What the commit holds is judged first, whatever attributes or settings make of it in a checkout, and then what the checkout
holds beside it; either is refused by itself. A file with the attribute `filter` is refused, as git then holds something
that only stands for it. A `README.md` the repo ignores is the one a job renders on `main` out of `CONTENT.md`, which is
read in its place; committed in any other way, or on a branch, it is refused.

**What it does not see**, so a review has to: whether `serves` is true, whether two users really need the part, a use
that never runs, and which of the functions in such a header only one application needs. It takes the word of the other
core repo's branch for a contract that is answered, so that branch has to be held by this check too. It does not see a
text of the repo's own that it does not know for one: whose first line is a blank one, begins with a byte order mark or
a capital, or is another one in a file of another name, or that is made at build time. A repo without a `functions` line
is not asked for what its headers offer. Nor does it see a name written so that nobody finds it (an escape, a letter
that only looks like it, a word in a `.lock` file), what a macro or a `.hpp` header offers, or that a user has the
part's name in a string or as a variable of its own. The comments are read as those of C, so a file of a language with
other ones does not count, and where a `//` stands in a pattern or a template the rest of that line is passed over,
which refuses a use that is there.

One command judges a checkout, uncommitted files included. It needs `git`, `cmake`, a C compiler and `gh` with a login:

```sh
cmake -DREPOSITORY=<checkout> -DNAMES=<owner>/<repo> -P .github/actions/neutral/check.cmake
```

## Running a conformance kit's drift checks

`drift.yml` checks a repository out, checks a conformance kit out OUTSIDE the workspace, builds the
kit with a pinned CMake and runs each check named in `checks` against the repository under test, so
no repository decides how its own checks are run.

```yaml
jobs:
  drift:
    uses: intisy/workflows/.github/workflows/drift.yml@main
    with:
      kit_repository: owner/conformance
      role: core
      checks: purity names core-gate core-sources benchmark vectors
      runners: '["ubuntu-latest","windows-latest","macos-latest"]'
    secrets:
      envPAT: ${{ secrets.PAT }}
```

`purity` and `names` read the workspace, `parity` reads it against the `MODULES` list of the core the
repository under test pins, checked out at its `siblings/core` by the repository's own
`repo.json`, and needs `language`. `core-gate`, `core-sources`, `benchmark` and `vectors` (the kit's
`vectors/core` corpus, sat by the core under test) read the core itself, so they are refused unless
`role` is `core`, and for that role the kit is built against the checkout under test rather than its
pinned core. `cross-process` measures a round trip between two processes over the standard's wire
transport under test and holds it to the kit's `benchmarks/cross-process.txt`, so it is refused unless `role`
is `standard`. The kit is built in Release, since a timing verdict from an
unoptimised build means nothing.

A language implementation, any `role` but `core`, `standard` and `kit`, is checked only by the kit it
adopted: a run whose `kit_ref` is not the commit its `repo.json` pins the kit at fails, naming
both, before anything is built (`.github/actions/check-kit-pin`). The pin is the dependency whose `id`
is the kit repository's own, whatever import name the repository gives it. So its drift caller's `kit_ref` and
that pin move in one change. `core` and `standard` cannot pin the kit, which pins them, so their
caller's `kit_ref` is their only pin.

The CMake is pinned (`cmake_version`) because the kit's platform-specific tests skip by exit code,
which needs CMake 3.29 or later; below that they fail instead. `test.yml` takes the same
`cmake_version` input, empty by default, through `.github/actions/setup-cmake`, which checks the
download against the release's published SHA-256 list.
It sets that CMake up with the other toolchains, before any build step, so a node build that
drives cmake itself reads the pinned one; such a repository sets `cmake_configure`, `cmake_build`
and `cmake_test` empty to skip the cmake steps of its own.

## Deploying and monitoring a service

`deploy-cloudflare.yml` publishes a Cloudflare Worker. `checks` is a newline separated list of
commands run in order first, so a version that cannot pass its own checks never reaches
Cloudflare, and a failing check stops the list rather than continuing to the next one. Deploying
from a developer machine needs no credential at all, because `wrangler login` holds an OAuth
session there; CI has no browser, so it needs `CLOUDFLARE_API_TOKEN`, and an empty one is reported
by name instead of reaching wrangler as an opaque auth failure. `CLOUDFLARE_ACCOUNT_ID` is a secret
rather than a committed value so the account id stays out of a public repository. `envPAT` reaches the
checks as `GH_TOKEN` as well as the checkout, because a build step that assembles its data from another
repository cannot do it with the job token, which is scoped to the calling repository alone.

`monitor.yml` turns a health endpoint into a notification: a service that reports its own status
cannot push that anywhere, so the run fails and GitHub emails the repository owner.
`unhealthy_jq` is a jq expression over the response body returning a string, where non-empty means
unhealthy; leave it empty to assert only that the request succeeded. Two behaviours matter more
than they look:

- An empty `url`, or a missing token while `require_token` is set, **skips and passes**. A fork
  that has deployed nothing is not permanently red.
- A `unhealthy_jq` that cannot be evaluated **fails**. Silently reporting healthy is the one
  outcome a monitor must never produce, so a malformed expression or an unexpected body is an
  error rather than a pass.

The caller owns the schedule, since how often a service is worth checking is its own business.
`cache_bust` (on by default) appends a unique query parameter so no intermediary can serve a stale
healthy response.

## Publishing one release from several platforms

`publish.yml` is single runner, so a project whose artifact is a COMPILED BINARY cannot use it to
put a Linux, a macOS and a Windows build into one release. `publish-matrix.yml` is that case and
only that case: a `build` job over a matrix of cells, each producing exactly one asset, and one
`release` job that creates the release once and uploads all of them.

A cell is a JSON object in the `cells` input rather than a set of per-platform inputs, because
what differs between platforms is open ended. A static Linux build needs a musl container and an
`apk` line; macOS needs neither and cannot be static at all. Those are input VALUES, so a consumer
repository still holds no workflow logic. A cell requires `runner`, `binary` and `asset_name`, and
may add `container`, `setup`, `configure`, `build` and `check`.

Three behaviours matter more than they look:

- **`dry_run` defaults to TRUE.** The run builds every cell and keeps each asset as a workflow
  artifact, and creates no release. A default that publishes is one typo away from publishing by
  accident, and a matrix is exactly the thing worth proving before it is pointed at a tag.
- **`check` runs on each cell against the BUILT file**, with `RELEASE_TAG` and `BINARY` in its
  environment, before the asset is staged. It is where an artifact is made to prove it is the
  version being published: a binary and a tag that disagree make every post-download verification
  wrong, and nothing else in a release pipeline notices.
- **The release job counts the assets against the cells and refuses a mismatch.** A download that
  matched nothing reads exactly like a clean run, and the release it creates is an empty release
  nobody notices until someone tries to download from it.

`fail-fast` is on deliberately: a release missing a platform is worse than no release, so the cells
still running would be building something nobody can publish.

**A cell whose container is minimal must install the shell the workflow uses.** Every step here
declares `shell: bash`, and `alpine` has no bash, nor the `git` that the checkout and the
non-tag guard need. So `setup` is the FIRST step in the job, before even the guard that
validates the cell, and the only one that is not `shell: bash`: it runs under `sh`. Measured
the hard way, because a `shell: bash` step in an alpine container does not report a missing
bash, it exits 127 having run none of its own lines.

**A dry run still wants a `tag`, and the reason is the `check`.** Untagged, `RELEASE_TAG` is the
branch name, so a check comparing it against a version refuses the build and says the binary is
`0.1.0` and is being published as `main`. That refusal is correct and it is not what a dry run
is for, so dispatch one as `-f dry_run=true -f tag=<the version the build will print>`: the
non-tag guard stays off, nothing is published, and the check is exercised against a tag that
does not exist yet, which is the one thing worth proving before it does.

**A CONTAINER cell needs the workspace marked safe, and the symptom names the wrong thing.**
`actions/checkout` adds the `safe.directory` entry under a temporary `HOME` and then restores
`HOME`, so every later git command in a container sees a workspace owned by another uid and
refuses it. The non-tag guard then reported a tag that existed as missing, because its
`>/dev/null 2>&1` had swallowed the refusal. Both halves are fixed: a step re-adds the entry,
and the guard prints what git said. **A redirect that hides an error turns a precise failure
into a confident wrong answer**, which is worth more than the two lines it saves.

## Gradle wrapper validation

Every workflow here that runs `./gradlew` first checks each committed `gradle-wrapper.jar` against
Gradle's published checksums, using `.github/actions/validate-gradle-wrapper`. The wrapper is an
executable binary that a build runs before any of the repository's own code, so a tampered one gets
arbitrary code execution in a job that may hold publishing credentials, and a diff review does not
catch it.

The check runs before the wrapper is made executable or invoked, since validating one after running
it proves nothing. A repository with no wrapper jar is skipped quietly rather than failed, so a
build that uses a system gradle is unaffected.

A failure means the jar does not match any Gradle release. That is either a corrupt or hand-edited
wrapper, in which case regenerate it with `./gradlew wrapper --gradle-version <version>`, or a
wrapper built from source, in which case pass its checksum through `allow-checksums`. Set
`validate_wrapper: false` on the caller to opt out, and expect to justify it.

## Line endings

`line_endings: true` on a `test.yml` caller fails the job when a tracked file is committed with
CRLF. It reads `git ls-files --eol` and looks at the **index** form only, because a checkout under
`core.autocrlf` is CRLF on disk by design and a check that read the working tree would fail every
Windows runner while proving nothing.

The repositories that need it are the ones pinning `* -text`, because that pin is what makes a
byte-comparing test hold on Windows and is also what removes git's own normalisation. Any writer
that emits CRLF then lands CRLF in the blob, and nothing says so: three such flips went unnoticed
in one ecosystem until an audit went looking for them.

It is **off by default**, because fourteen repositories here carry CRLF blobs today and
renormalising them is its own piece of work rather than something a shared workflow should spring
on them. Turn it on per repository, and name a legitimate exception with
`line_endings_exempt: '*.bat'`. The fix for a real hit is `git add --renormalize .` and a commit.

A repository whose jobs stand in `ci.json` takes `shared/line-endings.json` instead. Its `exempt` takes the same patterns,
separated by commas.

## Changes of a fork against its original

`shared/fork-diff.json` keeps a renamed derivative honest about what it changed, as a job with `"history": true`. A file
that differs from `baseline`, a tag in the repository itself, carries the `marker`, and a file of the baseline that
carries it differs. A deletion cannot carry a notice, so each stands in `allow-deleted`; `exclude` names the changed
files whose format takes no comment. An added file is not judged.

## A registry of standards

`shared/standards-registry.json` checks the definitions of a registry against its `repo.json` and its index, as a job
with `"login": "read"`.

## Reusable workflows and this repository's own

Every file in `.github/workflows/` here is a reusable workflow that other repositories call,
**unless its name starts with `self-`**. A `self-` file is this repository's own CI: it declares no
`workflow_call`, nothing outside can reach it, and it exists only to test or document this
repository. Its display name is prefixed `Self:` so the two are also distinguishable in the Actions
run list, which shows names rather than filenames.

The convention exists because the alternative was tried. `tests.yml` sat next to `test.yml` with no
hint that one was callable and one was not, and `generate-readme.yml` carried the same display name
as the reusable `readme.yml`, making them impossible to tell apart in the UI.

The two cannot simply be folded into one file each. A reusable workflow cannot reliably trigger
itself: `workflow_call` inputs are unpopulated when the same workflow runs on `push`, so
`test.yml`'s `run: ${{ inputs.node_test }}` would execute nothing, and under `workflow_call`
`github.event_name` reports the caller's event, so the two paths cannot be told apart from inside.

A consumer repository's thin caller is a third thing again, named for what it does in that
repository (`ci.yml`, `readme.yml`), and lives there rather than here.

## Branch names

A caller's own `on: push: branches:` trigger is the only place a branch name may be written
literally, because a reusable workflow cannot parameterise its own trigger.

Everywhere else, a reusable workflow takes the branch as an input: `default_branch` for the branch
it works on, `development_branch` for the branch work lands on. So no reusable workflow here
contains `main`, `master`, `stable`, `development` or `experimental` as a literal, and
`npm-dual-publish`'s `workflow check` fails when one appears.

## Pinning a ref

A caller's `uses:` pins a ref in this repository, which the calling repository does not control.
Renaming or deleting a branch here invalidates every `uses:` pinned to it across every consumer,
and nothing reports it: each broken reference stays silent until that caller next runs, so one
rename can leave hundreds of references dead for as long as nobody triggers them. Pin the default
branch or a tag, and treat a branch rename here as a fleet-wide breaking change.

## License

[![Apache License 2.0](https://img.shields.io/badge/License-Apache_2.0-blue.svg)](LICENSE)
