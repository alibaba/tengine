#!/bin/sh
#
# Hardens apt on GitHub-hosted Ubuntu runners before `apt update`:
#
#   1. Configures Acquire::Retries so intermittent Ubuntu EC2/Azure mirror
#      503s and connection resets do not fail the whole job.
#   2. Drops any pre-installed packages.microsoft.com apt sources under
#      /etc/apt/sources.list.d/, which intermittently answer 403 Forbidden
#      and break `apt update`; no workflow here installs packages from it.
#
# Options:
#   --etc-apt DIR   target apt configuration directory [/etc/apt]
#
# Used by the GitHub Actions workflows under .github/workflows/.
#

set -eu

APT_ETC=/etc/apt
while [ $# -gt 0 ]; do
    case "$1" in
        --etc-apt)
            [ $# -ge 2 ] || { echo "${0##*/}: --etc-apt requires a directory" >&2; exit 2; }
            APT_ETC=$2
            shift 2
            ;;
        -h|--help)
            sed -n '3,/^$/p' "$0" | sed -e 's/^#\{1,2\} \{0,1\}//'
            exit 0
            ;;
        *)
            echo "${0##*/}: unknown option: $1" >&2
            exit 2
            ;;
    esac
done

[ -d "$APT_ETC" ] || { echo "${0##*/}: apt directory not found: $APT_ETC" >&2; exit 1; }

SUDO=
if [ "$(id -u)" -ne 0 ] && [ ! -w "$APT_ETC" ]; then
    SUDO=sudo
fi

# Retry transient mirror 503 / connection resets instead of failing the job.
$SUDO mkdir -p "$APT_ETC/apt.conf.d"
printf 'Acquire::Retries "5";\n' | $SUDO tee "$APT_ETC/apt.conf.d/80-retries" >/dev/null

# Drop pre-installed packages.microsoft.com drop-in sources (both known
# filenames and any other .list/.sources file referencing that host).
if [ -d "$APT_ETC/sources.list.d" ]; then
    for f in "$APT_ETC/sources.list.d"/*.list "$APT_ETC/sources.list.d"/*.sources; do
        [ -f "$f" ] || [ -L "$f" ] || continue
        case "${f##*/}" in
            microsoft-prod.list|microsoft-prod.sources)
                echo "apt-harden: removing $f"
                $SUDO rm -f "$f"
                continue
                ;;
        esac
        if [ -f "$f" ] && $SUDO grep -qi 'packages\.microsoft\.com' "$f"; then
            echo "apt-harden: removing $f"
            $SUDO rm -f "$f"
        fi
    done
fi
