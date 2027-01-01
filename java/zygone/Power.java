// Copyright (C) 2026 ravindu644 <droidcasts@protonmail.com>
// SPDX-License-Identifier: GPL-3.0-or-later
package zygone;

import android.os.IBinder;
import android.os.Parcel;
import android.view.SurfaceControl;

import java.util.ArrayList;
import java.util.List;
import java.util.TreeSet;

/**
 * Tells the power HAL that a finger is on the panel, as Android does for its own touches
 * (InputDispatcher pokes PowerManagerService, which calls setBoost(INTERACTION)). Zygone holds the
 * touchscreen, so Android sends none. Many vendors raise the CPU's and the GPU's clocks for it.
 */
final class Power {
    private static final String NAME = "android.hardware.power.IPower";
    private static final int SET_BOOST = 3, IS_BOOST_SUPPORTED = 4; // the order in IPower.aidl
    private static final int INTERACTION = 0;
    private static IBinder hal;
    private static boolean asked;

    static void interaction() {
        try {
            if (!asked) {
                asked = true;
                hal = supported();
                System.err.println(hal == null ? "no touch boost: the power HAL has none" : "touch boost");
            }
            if (hal == null)
                return;
            Parcel data = Parcel.obtain();
            data.writeInterfaceToken(NAME);
            data.writeInt(INTERACTION);
            data.writeInt(0); // its duration: the vendor's own
            hal.transact(SET_BOOST, data, null, IBinder.FLAG_ONEWAY);
            data.recycle();
        } catch (Exception e) {
            hal = null; // and the visit goes on without it
            System.err.println("no touch boost: " + e);
        }
    }

    private static final String VRR = "com.oplus.vrr.IOPlusRefreshRate";
    private static final int SET_EXTERNAL_REFRESH_RATE_STATUS = 1;
    private static boolean held, noVrr;

    /**
     * ColorOS lowers the panel's refresh rate when Android sees no touches (its TouchIdle vote, 50 Hz on a
     * OnePlus Pad), and Zygone holds the touchscreen. Oplus's vrr service switches that vote off, as Anland
     * does it (OplusRefreshRateLease, commit 796b20a): a setFrameRate() vote does not help there. The switch
     * is the whole phone's, so it is given back whenever the panel is Android's again. Nothing on other phones.
     */
    static synchronized void holdRefreshRate(boolean hold) {
        if (hold == held || noVrr)
            return;
        Parcel data = Parcel.obtain(), reply = Parcel.obtain();
        try {
            IBinder vrr = (IBinder) Class.forName("android.os.ServiceManager")
                    .getMethod("checkService", String.class).invoke(null, "oplus_vrr_service");
            if (vrr == null) {
                noVrr = true; // not an Oplus phone, or Android's UI is gone
                return;
            }
            data.writeInterfaceToken(VRR);
            data.writeInt(hold ? 1 : 0);
            vrr.transact(SET_EXTERNAL_REFRESH_RATE_STATUS, data, reply, 0);
            reply.readException();
            held = hold;
            System.err.println(hold ? "ColorOS's refresh rate held up" : "ColorOS's refresh rate given back");
        } catch (Exception e) {
            // Tried again next time; zygone gives it back after this process in any case.
            System.err.println("ColorOS's refresh rate " + (hold ? "not held: " : "not given back: ") + e);
        } finally {
            data.recycle();
            reply.recycle();
        }
    }

    private static final int TRIES = 5;
    private static final float NEAR = 0.03f; // of the rate: a measured 60.65 is 60, and 48 is not 50
    private static final Object PINNING = new Object(); // not the class, which the way out needs at once
    private static volatile int pins;

    /**
     * In a takeover nobody steers the panel's refresh rate: the switch above went with Android's UI, and
     * SurfaceFlinger keeps the limits of the system_server that is gone. A OnePlus Pad 2 Pro stayed at 50 Hz of its
     * 120 so. This allows it one rate, hz, with the call system_server sets its own limits with, and the next
     * system_server sets them anew. A panel without hz gets the next faster one, or its fastest.
     * Another rate that is asked for meanwhile ends the work on this one.
     * shortcut: Android 12 and later, 11 has other names for all of this; add them when an 11 is seen to be slow.
     */
    static void pinRefreshRate(int hz) {
        int mine = ++pins;
        Thread pin = new Thread(() -> { // it waits for the panel, and the guest does not
            synchronized (PINNING) {
                PINNING.notifyAll();
                pin(hz, mine);
            }
        }, "refresh rate");
        pin.setDaemon(true);
        pin.start();
    }

    /** The panel goes off, where there is no rate to measure. */
    static void stopPinning() {
        pins++;
    }

    /** The rates pinRefreshRate() can hold this panel at, in whole Hz from the slowest up. None before Android 12. */
    static int[] rates() {
        try {
            Object info = displayInfo();
            TreeSet<Integer> rates = new TreeSet<>();
            for (Object mode : modes(info, activeMode(info)))
                if (rate(mode) > 19.5f) // REFRESH_LEAST: some panels idle at 1
                    rates.add(Math.round(rate(mode)));
            System.err.println("the panel can refresh at " + rates + " Hz");
            return rates.stream().mapToInt(Integer::intValue).toArray();
        } catch (ReflectiveOperationException | RuntimeException e) {
            System.err.println("no choice of refresh rates: " + e);
            return new int[0];
        }
    }

    /** Those the panel goes to without a blink: of the size and the group of the one it is in. */
    private static List<Object> modes(Object info, Object now) throws ReflectiveOperationException {
        List<Object> modes = new ArrayList<>();
        for (Object mode : (Object[]) field(info, "supportedDisplayModes"))
            if (field(mode, "width").equals(field(now, "width")) && field(mode, "height").equals(field(now, "height"))
                    && field(mode, "group").equals(field(now, "group")))
                modes.add(mode);
        return modes;
    }

    /** Not a sleep: another rate takes over at once. False then. */
    private static boolean waited(long ms, int mine) throws InterruptedException {
        long end = System.nanoTime() / 1000000 + ms;
        for (long left = ms; left > 0 && mine == pins; left = end - System.nanoTime() / 1000000)
            PINNING.wait(left); // one that came too late to be held wakes us too
        return mine == pins;
    }

    private static void pin(int hz, int mine) {
        if (mine != pins) // a guest may ask for twenty a second
            return;
        try {
            Object info = displayInfo(), now = activeMode(info), best = null;
            List<Object> modes = modes(info, now);
            for (Object mode : modes)
                if (best == null || (rate(best) < hz - 0.5f ? rate(mode) > rate(best)
                        : rate(mode) > hz - 0.5f && rate(mode) < rate(best)))
                    best = mode;
            // Android may let apps draw at a part of the panel's rate only, 60 on one that has just 120.
            float drawn = rate(best), times = drawn / hz;
            if (times > 1.5f && Math.abs(times - Math.round(times)) < NEAR)
                drawn = hz;
            IBinder display = Backlight.builtInDisplay();
            Object limits = SurfaceControl.class.getMethod("getDesiredDisplayModeSpecs", IBinder.class)
                    .invoke(null, display);
            String before = limits.toString();
            // Limits it has already change nothing: a OnePlus Pad 2 Pro ran at 50 Hz under 120 to 120. So first those of
            // the mode it is in, which makes the next ones new.
            if (now != best)
                allowOnly(display, limits, now, rate(now));
            System.err.println("refresh rate " + (allowOnly(display, limits, best, drawn) ? "held at " : "refused at ")
                    + drawn + " Hz, it was " + rate(now) + " with " + before);
            // Its word for it is no proof: right after the panel was turned off and on, a Galaxy A16 said 90 Hz and
            // went on at 60. So the real rate is measured, and stepped to first.
            for (int tries = 0; tries <= TRIES; tries++) {
                if (!waited(1000, mine))
                    return;
                float pace = pace();
                System.err.println(pace == 0 ? "the panel's refresh came late"
                        : "the panel refreshes at " + pace + " Hz");
                if (Math.abs(pace - drawn) < drawn * NEAR)
                    return;
                if (pace == 0 || tries == TRIES)
                    continue;
                Object real = best;
                for (Object mode : modes)
                    if (Math.abs(rate(mode) - pace) < Math.abs(rate(real) - pace))
                        real = mode;
                allowOnly(display, limits, real, rate(real));
                if (!waited(500, mine)) // or it never leaves the one it believes it has
                    return;
                allowOnly(display, limits, best, drawn);
            }
            System.err.println("the refresh rate is not held: this phone keeps to its own");
        } catch (ReflectiveOperationException | RuntimeException | InterruptedException e) {
            System.err.println("the refresh rate is not held: " + e); // the guest runs at whatever it is
        }
    }

    /** How often the panel really refreshes in a second, 0 when it does not. Takes a thread without a looper. */
    private static native float pace();

    private static Object field(Object of, String name) throws ReflectiveOperationException {
        return of.getClass().getField(name).get(of);
    }

    /** SurfaceControl.DynamicDisplayInfo of the phone's own panel. */
    private static Object displayInfo() throws ReflectiveOperationException {
        try {
            return SurfaceControl.class.getMethod("getDynamicDisplayInfo", long.class)
                    .invoke(null, Backlight.builtInId());
        } catch (NoSuchMethodException beforeAndroid14) {
            return SurfaceControl.class.getMethod("getDynamicDisplayInfo", IBinder.class)
                    .invoke(null, Backlight.builtInDisplay());
        }
    }

    private static Object activeMode(Object info) throws ReflectiveOperationException {
        for (Object mode : (Object[]) field(info, "supportedDisplayModes"))
            if (field(mode, "id").equals(field(info, "activeDisplayModeId")))
                return mode;
        throw new IllegalStateException("the panel is in no mode it has");
    }

    private static float rate(Object mode) throws ReflectiveOperationException {
        try {
            return (Float) field(mode, "peakRefreshRate");
        } catch (NoSuchFieldException beforeAndroid15) {
            return (Float) field(mode, "refreshRate");
        }
    }

    private static boolean allowOnly(IBinder display, Object limits, Object mode, float drawn)
            throws ReflectiveOperationException {
        limits.getClass().getField("defaultMode").set(limits, field(mode, "id")); // refused outside the limits
        for (String who : new String[] {"primary", "appRequest"})
            limit(limits, who, rate(mode), drawn);
        return (Boolean) SurfaceControl.class
                .getMethod("setDesiredDisplayModeSpecs", IBinder.class, limits.getClass())
                .invoke(null, display, limits);
    }

    /** Android 14 split each range in two: the panel's, and what is drawn for it. */
    private static void limit(Object limits, String who, float rate, float drawn)
            throws ReflectiveOperationException {
        try {
            Object ranges = field(limits, who + "Ranges");
            for (String part : new String[] {"physical", "render"}) {
                Object range = field(ranges, part);
                range.getClass().getField("min").setFloat(range, part.equals("render") ? drawn : rate);
                range.getClass().getField("max").setFloat(range, part.equals("render") ? drawn : rate);
            }
        } catch (NoSuchFieldException beforeAndroid14) {
            limits.getClass().getField(who + "RefreshRateMin").setFloat(limits, rate);
            limits.getClass().getField(who + "RefreshRateMax").setFloat(limits, rate);
        }
    }

    private static IBinder supported() throws Exception {
        IBinder power = (IBinder) Class.forName("android.os.ServiceManager")
                .getMethod("getService", String.class).invoke(null, NAME + "/default");
        if (power == null)
            return null;
        Parcel data = Parcel.obtain(), reply = Parcel.obtain();
        data.writeInterfaceToken(NAME);
        data.writeInt(INTERACTION);
        power.transact(IS_BOOST_SUPPORTED, data, reply, 0);
        reply.readException();
        boolean yes = reply.readInt() != 0;
        data.recycle();
        reply.recycle();
        return yes ? power : null;
    }
}
