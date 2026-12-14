#!/usr/bin/env bash
# Run the self-checking test carts in tests/regression headlessly.
#
# Usage: tests/run_regression.sh [-v] [femto8-binary] [cart...]
#
#   -v      show the failing test cases of carts that fail
#   binary  defaults to build-<platform>/femto8 (as built by make)
#   cart    run only these carts (default: every tests/regression/*.p8
#           except the gen_*.p8 generators, which need real PICO-8)
#
# Each cart prints "<case>: PASS" / "<case>: FAIL" lines via printh(), and
# most finish with an "N/M passed" summary (see test_fwk.lua). A cart
# passes if it prints no FAIL line and either a summary with every case
# passed or at least one PASS line.
#
# Carts run at the normal frame rate: some audio stat() tests wait a few
# frames for the audio thread, which --no-frame-delay would skip.
#
# The carts run from a temporary copy of tests/, so the files they write
# (cstore() carts, cartdata) neither end up in the source tree nor carry
# over from one run to the next.

set -u

verbose=0
if [ "${1:-}" = "-v" ]; then
    verbose=1
    shift
fi

repo_dir=$(cd "$(dirname "$0")/.." && pwd)
regression_dir="$repo_dir/tests/regression"

case "$(uname -s)" in
    Linux*)               platform=linux ;;
    Darwin*)              platform=mac ;;
    MINGW*|MSYS*|CYGWIN*) platform=windows ;;
    *)                    platform=linux ;;
esac

bin=${1:-"$repo_dir/build-$platform/femto8"}
[ $# -gt 0 ] && shift
case "$bin" in
    /*) ;;
    *) bin="$(pwd)/$bin" ;;
esac
if [ ! -x "$bin" ] && [ -x "$bin.exe" ]; then
    bin="$bin.exe"
fi
if [ ! -x "$bin" ]; then
    echo "femto8 binary not found: $bin (build it with make first)" >&2
    exit 2
fi

if [ $# -gt 0 ]; then
    carts=("$@")
else
    carts=()
    for f in "$regression_dir"/*.p8; do
        case "$(basename "$f")" in
            gen_*) continue ;;
        esac
        carts+=("$f")
    done
fi

work_dir=$(mktemp -d "${TMPDIR:-/tmp}/femto8-regression.XXXXXX") || exit 2
trap 'rm -rf "$work_dir"' EXIT
cp -R "$regression_dir" "$work_dir/regression"
# test_load.p8 loads ../test_load1.p8
cp "$repo_dir/tests/test_load1.p8" "$work_dir/"

timeout_cmd=()
if command -v timeout >/dev/null 2>&1; then
    timeout_cmd=(timeout 300)
fi

export SDL_VIDEODRIVER=${SDL_VIDEODRIVER:-dummy}
export SDL_AUDIODRIVER=${SDL_AUDIODRIVER:-dummy}

passed=0
failed=0
failed_carts=()

for cart in "${carts[@]}"; do
    name=$(basename "$cart")
    case "$cart" in
        "$regression_dir"/*) cart_dir="$work_dir/regression" ;;
        *) cart_dir=$(cd "$(dirname "$cart")" && pwd) ;;
    esac
    # Run from the cart's directory so #include and relative load() work
    out=$(cd "$cart_dir" && "${timeout_cmd[@]}" "$bin" -x "$name" 2>&1 </dev/null)
    status=$?

    fails=$(printf '%s\n' "$out" | grep -E ': FAIL( |$)')
    summary=$(printf '%s\n' "$out" | grep -E '^[0-9]+/[0-9]+ passed' | tail -n 1)

    ok=0
    if [ -z "$fails" ]; then
        if [ -n "$summary" ]; then
            done_count=${summary%%/*}
            rest=${summary#*/}
            total=${rest%% *}
            [ "$done_count" = "$total" ] && ok=1
        elif printf '%s\n' "$out" | grep -qE ': PASS( |$)'; then
            ok=1
        fi
    fi
    [ $status -eq 124 ] && ok=0

    if [ $ok -eq 1 ]; then
        passed=$((passed + 1))
        printf 'PASS  %s%s\n' "$name" "${summary:+  ($summary)}"
    else
        failed=$((failed + 1))
        failed_carts+=("$name")
        if [ $status -eq 124 ]; then
            reason="timed out"
        elif [ -n "$summary" ]; then
            reason=$summary
        elif [ -z "$fails" ]; then
            reason="no result (exit status $status)"
        else
            reason="failed"
        fi
        printf 'FAIL  %s  (%s)\n' "$name" "$reason"
        if [ $verbose -eq 1 ]; then
            if [ -n "$fails" ]; then
                printf '%s\n' "$out" | grep -E ': FAIL( |$)|!=|error' | sed 's/^/        /'
            else
                printf '%s\n' "$out" | tail -n 10 | sed 's/^/        /'
            fi
        fi
    fi
done

echo
echo "$passed passed, $failed failed"
if [ $failed -gt 0 ]; then
    echo "failed: ${failed_carts[*]}"
    exit 1
fi
exit 0
