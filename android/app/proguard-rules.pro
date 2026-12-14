# kotlinx.serialization: le regole arrivano con la libreria (consumer rules).
# Le classi @Serializable dell'app restano con i loro serializer generati.
-keepattributes *Annotation*, InnerClasses
-keepclassmembers @kotlinx.serialization.Serializable class app.nesson1.** {
    *** Companion;
    kotlinx.serialization.KSerializer serializer(...);
}
