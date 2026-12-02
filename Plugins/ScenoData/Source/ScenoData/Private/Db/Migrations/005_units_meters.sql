-- Migration 005 : positions de fixtures en metres metier (etape E02, decision D3).
-- La base stockait des centimetres Unreal (repere moteur) ; le metier raisonne en
-- metres et la conversion se fait desormais a la frontiere du repo.
-- Les angles restent en degres des deux cotes : aucune conversion.
-- Une base neuve n'a aucune ligne : l'instruction ne modifie rien.
-- Les longueurs de cable (length_m) sont deja en metres : elles ne bougent pas.

UPDATE fixture SET pos_x = pos_x / 100.0, pos_y = pos_y / 100.0, pos_z = pos_z / 100.0;
