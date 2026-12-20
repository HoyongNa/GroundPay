-keep class ai.groundstudio.pay.GroundPayNative { *; }
-keep class ai.groundstudio.pay.GroundPayHceService { *; }
-keepclasseswithmembernames class * {
    native <methods>;
}
-dontwarn kotlin.**
