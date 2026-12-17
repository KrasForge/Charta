#!/bin/sh
set -eu

repo_root=${GITHUB_WORKSPACE:-.}
cd "$repo_root"

capture_emulator_evidence() {
    adb logcat -d -v time > "$repo_root/android-logcat.txt" || true
    adb shell dumpsys activity activities > "$repo_root/android-activities.txt" || true
}
trap capture_emulator_evidence EXIT

app_package=com.ikore.doodlebound
test_package=com.ikore.doodlebound.test

focused_window() {
    adb shell dumpsys window 2>/dev/null | grep -m 1 'mCurrentFocus=' || true
}

# Tap a view of the focused window by resource id, using a uiautomator hierarchy dump.
tap_view_by_id() {
    adb shell uiautomator dump /data/local/tmp/smoke-ui.xml > /dev/null 2>&1 || return 1
    view_bounds=$(adb shell cat /data/local/tmp/smoke-ui.xml | tr '>' '\n' \
        | grep -F "resource-id=\"$1\"" \
        | sed -n 's/.*bounds="\[\([0-9]*\),\([0-9]*\)\]\[\([0-9]*\),\([0-9]*\)\]".*/\1 \2 \3 \4/p' \
        | head -n 1)
    [ -n "$view_bounds" ] || return 1
    # shellcheck disable=SC2086
    set -- $view_bounds
    adb shell input tap $(( ($1 + $3) / 2 )) $(( ($2 + $4) / 2 ))
}

# Hosted emulators often boot under heavy CPU load, and System UI can miss its startup
# deadline. The system then shows an "Application Not Responding: com.android.systemui"
# dialog that holds input focus. Tests that read the active window or send Back would talk
# to that dialog instead of the app, so close any system error dialog first. "Wait" keeps
# the process; the loop catches a dialog that comes back.
dismiss_system_error_dialogs() {
    dialog_attempts=0
    while focused_window | grep -qE 'Application (Not Responding|Error)'; do
        dialog_attempts=$((dialog_attempts + 1))
        if [ "$dialog_attempts" -gt 10 ]; then
            echo "A system error dialog still has focus: $(focused_window)" >&2
            return 1
        fi
        echo "Closing system error dialog: $(focused_window)" >&2
        adb shell am broadcast -a android.intent.action.CLOSE_SYSTEM_DIALOGS > /dev/null 2>&1 || true
        sleep 1
        if focused_window | grep -qE 'Application (Not Responding|Error)'; then
            tap_view_by_id android:id/aerr_wait \
                || tap_view_by_id android:id/aerr_close \
                || adb shell input keyevent KEYCODE_BACK \
                || true
        fi
        sleep 2
    done
}

# `am instrument -w` returns when the runner reports its result. The activity manager then
# force-stops the target package ("finished inst") on its own schedule. A launch issued
# before that stop is killed with it, so wait until the instrumented process is gone.
wait_for_app_exit() {
    exit_attempts=0
    while adb shell pidof "$app_package" > /dev/null 2>&1; do
        exit_attempts=$((exit_attempts + 1))
        if [ "$exit_attempts" -ge 30 ]; then
            echo "$app_package is still running 30 s after instrumentation finished" >&2
            return 1
        fi
        sleep 1
    done
}

# A forked app process only takes its package name once it binds the application, so
# pidof can miss a process that is still starting. Poll instead of checking once.
wait_for_app_process() {
    start_attempts=0
    until adb shell pidof "$app_package" > "$1" 2>/dev/null && [ -s "$1" ]; do
        start_attempts=$((start_attempts + 1))
        if [ "$start_attempts" -ge 15 ]; then
            return 1
        fi
        sleep 1
    done
}

# On hosted API 29 emulators, a single `am start -W` immediately after force-stop can lose
# focus to Launcher3 and return LaunchState: UNKNOWN. Retry up to 3 times before failing.
launch_app_and_wait_pid() {
    pid_file=$1
    shift
    for launch_try in 1 2 3; do
        dismiss_system_error_dialogs
        adb shell am start -W "$@" -n "$app_package/.MainActivity" || true
        if wait_for_app_process "$pid_file"; then
            return 0
        fi
        echo "Launch attempt $launch_try did not start $app_package; focus: $(focused_window)" >&2
        sleep 2
    done
    echo "$app_package did not start after 3 attempts; focus: $(focused_window)" >&2
    return 1
}

# Revoke CAMERA from the host before starting instrumentation so API 29 does not kill an
# in-flight test process when revoking permissions.
revoke_camera_from_host() {
    adb shell pm revoke "$app_package" android.permission.CAMERA > /dev/null 2>&1 || true
    wait_for_app_exit
}

run_filtered_test() {
    recovery_test_filter=$1
    recovery_result_dir="$repo_root/$2"
    recovery_stage=$3
    mkdir -p "$recovery_result_dir"
    dismiss_system_error_dialogs

    if [ -n "$recovery_stage" ]; then
        adb shell am instrument -w -r -e class "$recovery_test_filter" \
            -e acceptanceRecoveryStage "$recovery_stage" \
            com.ikore.doodlebound.test/androidx.test.runner.AndroidJUnitRunner \
            > "$recovery_result_dir/direct-runner.txt" 2>&1
    else
        adb shell am instrument -w -r -e class "$recovery_test_filter" \
            com.ikore.doodlebound.test/androidx.test.runner.AndroidJUnitRunner \
            > "$recovery_result_dir/direct-runner.txt" 2>&1
    fi
    if ! grep -F 'OK (1 test)' "$recovery_result_dir/direct-runner.txt"; then
        # Surface the failure in the job log; the result file only reaches the artifact.
        echo "::group::$recovery_test_filter failed" >&2
        cat "$recovery_result_dir/direct-runner.txt" >&2
        adb shell dumpsys window | grep -E 'mCurrentFocus|mFocusedApp' >&2 || true
        echo "::endgroup::" >&2
        return 1
    fi
    wait_for_app_exit
}

# sys.boot_completed can flip before the package manager accepts installs; wait for it.
wait_for_package_service() {
    attempts=0
    until adb shell cmd package list packages android > /dev/null 2>&1; do
        attempts=$((attempts + 1))
        if [ "$attempts" -ge 60 ]; then
            echo 'Package service did not become ready within 120 s' >&2
            return 1
        fi
        sleep 2
    done
}

install_apk() {
    for attempt in 1 2 3; do
        wait_for_package_service
        if adb install "$@"; then
            return 0
        fi
        echo "adb install $* failed (attempt $attempt); waiting for the device" >&2
        adb wait-for-device
        sleep 10
    done
    return 1
}

adb wait-for-device
wait_for_package_service
install_apk -r android/app/build/outputs/apk/debug/app-debug.apk
install_apk -r -t android/app/build/outputs/apk/androidTest/debug/app-debug-androidTest.apk
adb logcat -c -b main -b crash
dismiss_system_error_dialogs
adb shell am start -W -n com.ikore.doodlebound/.MainActivity
sleep 8
adb shell pidof com.ikore.doodlebound
# Check the activity stack now, while the app runs: connectedDebugAndroidTest at the end
# uninstalls both APKs, so a check after it can never find the package.
adb shell dumpsys activity activities > android-activities-launch.txt
grep -F 'com.ikore.doodlebound/.MainActivity' android-activities-launch.txt
adb shell am force-stop com.ikore.doodlebound

run_filtered_test \
    'com.ikore.doodlebound.AcceptanceRecoveryTest#seedRunCheckpointForHostProcessDeath' \
    android/app/build/outputs/androidTest-results/process-death-seed \
    seed

# The seed run can leave androidx.test's empty activity (from the test package) on top of the
# app's task. Stop the test package so that activity is gone, then launch MainActivity in a
# fresh task (FLAG_ACTIVITY_NEW_TASK | FLAG_ACTIVITY_CLEAR_TASK = 0x10008000). The checkpoint
# under test lives in SharedPreferences, so neither step touches it.
adb shell am force-stop "$test_package"
restore_result_dir="$repo_root/android/app/build/outputs/androidTest-results/process-death-restore"
mkdir -p "$restore_result_dir"
launch_app_and_wait_pid "$restore_result_dir/pid-before-force-stop.txt" -f 0x10008000
test -s "$restore_result_dir/pid-before-force-stop.txt"
adb shell am force-stop com.ikore.doodlebound
adb get-state > /dev/null
if adb shell pidof com.ikore.doodlebound > "$restore_result_dir/pid-after-force-stop.txt"; then
    test ! -s "$restore_result_dir/pid-after-force-stop.txt"
fi
test ! -s "$restore_result_dir/pid-after-force-stop.txt"
printf '%s\n' 'Host force-stop completed; target process is absent.' \
    > "$restore_result_dir/force-stop-result.txt"

run_filtered_test \
    'com.ikore.doodlebound.AcceptanceRecoveryTest#restoreRunCheckpointAfterHostProcessDeath' \
    android/app/build/outputs/androidTest-results/process-death-restore \
    restore
revoke_camera_from_host
run_filtered_test \
    'com.ikore.doodlebound.AcceptanceRecoveryTest#deniedCameraPermissionOffersNonCameraFallbacks' \
    android/app/build/outputs/androidTest-results/acceptance-denied-camera \
    ''
run_filtered_test \
    'com.ikore.doodlebound.AcceptanceRecoveryTest#cancelledPhotoPickerReturnsToHome' \
    android/app/build/outputs/androidTest-results/acceptance-picker-cancel \
    ''

revoke_camera_from_host
dismiss_system_error_dialogs
cd "$repo_root/android"
./gradlew --no-daemon :app:connectedDebugAndroidTest
cd "$repo_root"
