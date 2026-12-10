package migration

import "database/sql"

type MigratorV4 struct{}

func (m MigratorV4) Migrate(tx *sql.Tx, opts *MigrationOptions) error {
	if !columnExists(tx, "tracks", "track_num") {
		_, err := tx.Exec(`
			ALTER TABLE tracks ADD COLUMN track_num INTEGER NOT NULL DEFAULT 1;
		`)
		if err != nil {
			return err
		}
	}
	return nil
}
