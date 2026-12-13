package org.codebeat;

import android.content.Context;
import android.hardware.biometrics.BiometricPrompt;
import android.os.CancellationSignal;

import java.util.concurrent.CountDownLatch;
import java.util.concurrent.Executor;
import java.util.concurrent.TimeUnit;

/**
 * Blocks the calling (background) thread until the system biometric prompt
 * (fingerprint/face enrolled on the device) succeeds, is cancelled, or
 * times out. Called from C++ via JNI on a worker thread.
 */
public class BiometricHelper {
    public static boolean authenticateUser(Context context) {
        final CountDownLatch latch = new CountDownLatch(1);
        final boolean[] success = {false};
        Executor executor = context.getMainExecutor();
        BiometricPrompt prompt = new BiometricPrompt.Builder(context)
                .setTitle("Unlock Codebeat")
                .setSubtitle("Use your fingerprint or face")
                .setNegativeButton("Use PIN", executor,
                        (dialog, which) -> latch.countDown())
                .build();
        prompt.authenticate(new CancellationSignal(), executor,
                new BiometricPrompt.AuthenticationCallback() {
                    @Override
                    public void onAuthenticationSucceeded(
                            BiometricPrompt.AuthenticationResult result) {
                        success[0] = true;
                        latch.countDown();
                    }

                    @Override
                    public void onAuthenticationError(int errorCode, CharSequence errString) {
                        latch.countDown();
                    }

                    @Override
                    public void onAuthenticationFailed() {
                        // Keep waiting: user can retry on the prompt itself.
                    }
                });
        try {
            latch.await(30, TimeUnit.SECONDS);
        } catch (InterruptedException e) {
            Thread.currentThread().interrupt();
        }
        return success[0];
    }
}
